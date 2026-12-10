// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "dlgTaskHelpers.hpp"
#include "Dialogs/Message.hpp"
#include "Dialogs/TextEntry.hpp"
#include "Device/Declaration.hpp"
#include "Engine/Task/Factory/AbstractTaskFactory.hpp"
#include "Interface.hpp"
#include "Logger/ExternalLogger.hpp"
#include "Task/ValidationErrorStrings.hpp"
#include "Language/Language.hpp"
#include "Task/SaveFile.hpp"
#include "Engine/Task/Ordered/OrderedTask.hpp"
#include "Engine/Task/Ordered/Points/OrderedTaskPoint.hpp"
#include "LocalPath.hpp"
#include "Repository/FileType.hpp"
#include "system/Path.hpp"
#include "util/TruncateString.hpp"
#include "BackendComponents.hpp"
#include "Components.hpp"
#include "DataComponents.hpp"
#include "Engine/Waypoint/Waypoints.hpp"
#include "Protection.hpp"
#include "Task/ProtectedTaskManager.hpp"

#include <cstring>

bool
OrderedTaskSave(OrderedTask &task)
{
  char fname[65] = "";
  if (!TextEntryDialog(fname, 64, _("Enter a task name")))
    return false;

  OrderedTaskSave(task, fname);
  return true;
}

void
OrderedTaskSave(OrderedTask &task, const char *name)
{
  const auto tasks_path =
    MakeLocalPath(GetFileTypeDefaultDir(FileType::TASK).c_str());

  char fname[69];
  CopyTruncateString(fname, 65, name);
  strcat(fname, ".tsk");
  task.SetName(fname);
  SaveTask(AllocatedPath::Build(tasks_path, fname), task);
}

void
CommitOrderedTask(OrderedTask &task)
{
  { // this must be done in thread lock because it potentially changes the
    // waypoints database
    ScopeSuspendAllThreads suspend;
    task.CheckDuplicateWaypoints(*data_components->waypoints);
    data_components->waypoints->Optimise();
  }

  backend_components->protected_task_manager->TaskCommit(task);
  backend_components->protected_task_manager->TaskSaveDefault();
}

void
DeclareOrderedTask(const OrderedTask &task) noexcept
{
  const auto errors = task.CheckTask();
  if (IsError(errors)) {
    ShowMessageBox(getTaskValidationErrors(errors), _("Declare task"),
                   MB_ICONEXCLAMATION);
    return;
  }

  const ComputerSettings &settings = CommonInterface::GetComputerSettings();
  Declaration decl(settings.logger, settings.plane, &task);
  ExternalLogger::Declare(decl, data_components->waypoints->GetHome().get());
}

void
ReverseOrderedTask(OrderedTask &task) noexcept
{
  if (task.TaskSize() < 2)
    return;

  const unsigned start_index = 0;
  const unsigned finish_index = task.TaskSize() - 1;
  auto start_wp = task.GetTaskPoint(start_index).GetWaypointPtr();
  auto finish_wp = task.GetTaskPoint(finish_index).GetWaypointPtr();

  if (start_wp->location != finish_wp->location) {
    // swap start/finish TP if at different location but leave OZ type intact
    task.Relocate(start_index, std::move(finish_wp));
    task.Relocate(finish_index, std::move(start_wp));

    // remove optional start points
    while (task.HasOptionalStarts())
      task.RemoveOptionalStart(0);
  }

  // reverse intermediate TPs order keeping the OZ type with the respective TP
  unsigned length = task.TaskSize()-1;
  for (unsigned i = 1; i < length - 1; ++i) {
    const OrderedTaskPoint &otp = task.GetTaskPoint(length - 1);
    if (!task.GetFactory().Insert(otp, i, false))
      return;
    if (!task.GetFactory().Remove(length, false))
      return;
  }
}
