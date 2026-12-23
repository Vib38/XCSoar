// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "TaskMiscPanel.hpp"
#include "TaskActionsPanel.hpp"
#include "TaskListPanel.hpp"
#include "Internal.hpp"
#include "Widget/VScrollWidget.hpp"

TaskMiscPanel::TaskMiscPanel(TaskManagerDialog &_dialog,
                             std::unique_ptr<OrderedTask> &_active_task,
                             bool *_task_modified) noexcept
  :dialog(_dialog)
{
  Add(std::make_unique<VScrollWidget>(std::make_unique<TaskActionsPanel>(dialog, *this, _active_task, _task_modified),
                                      dialog.GetLook()));

  Add(CreateTaskListPanel(dialog, _active_task, _task_modified));
}

void
TaskMiscPanel::ReClick() noexcept
{
  if (GetCurrentIndex() > 0) {
    SetCurrent(PAGE_ACTIONS);
    /* also if the map was enlarged */
    dialog.RestoreTaskView();
    dialog.SetMapVisible(false);
  } else
    PagerWidget::ReClick();
}

void
TaskMiscPanel::Show(const PixelRect &rc) noexcept
{
  SetCurrent(PAGE_ACTIONS);
  PagerWidget::Show(rc);
}
