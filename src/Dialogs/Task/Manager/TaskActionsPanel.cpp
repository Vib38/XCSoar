// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "TaskActionsPanel.hpp"
#include "TaskMiscPanel.hpp"
#include "TaskListPanel.hpp"
#include "Internal.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Font.hpp"
#include "../dlgTaskHelpers.hpp"
#include "Dialogs/Message.hpp"
#include "Logger/ExternalLogger.hpp"
#include "Simulator.hpp"
#include "Language/Language.hpp"
#include "Interface.hpp"
#include "Device/Declaration.hpp"
#include "Task/ValidationErrorStrings.hpp"
#include "Task/QRScanner.hpp"
#ifdef HAVE_ZXING
#include "Dialogs/Task/TaskQRCodeDialog.hpp"
#endif
#include "Engine/Task/Ordered/OrderedTask.hpp"
#include "Engine/Task/Factory/AbstractTaskFactory.hpp"
#include "Engine/Waypoint/Waypoints.hpp"
#include "Components.hpp"
#include "DataComponents.hpp"

#include <algorithm>

TaskActionsPanel::TaskActionsPanel(TaskManagerDialog &_dialog,
                                   TaskMiscPanel &_parent,
                                   std::unique_ptr<OrderedTask> &_active_task,
                                   bool *_task_modified) noexcept
  :RowFormWidget(_dialog.GetLook()),
   dialog(_dialog), parent(_parent),
   active_task(_active_task), task_modified(_task_modified) {}

void
TaskActionsPanel::SaveTask()
{
  AbstractTaskFactory &factory = active_task->GetFactory();
  factory.UpdateStatsGeometry();
  if (factory.CheckAddFinish())
    factory.UpdateGeometry();

  const auto errors = active_task->CheckTask();
  if (!IsError(errors)) {
    if (!OrderedTaskSave(*active_task))
      return;

    *task_modified = true;
    dialog.UpdateCaption();
    DirtyTaskListPanel();
  } else {
    ShowMessageBox(getTaskValidationErrors(errors), _("Task not saved"),
        MB_ICONEXCLAMATION);
  }
}

inline void
TaskActionsPanel::OnBrowseClicked()
{
  parent.SetCurrent(parent.PAGE_LIST);
  dialog.SetMapVisible(true);
}

inline void
TaskActionsPanel::OnNewTaskClicked()
{
  if ((active_task->TaskSize() < 2) ||
      (ShowMessageBox(_("Create new task?"), _("Task New"),
                   MB_YESNO|MB_ICONQUESTION) == IDYES)) {
    active_task->Clear();
    active_task->SetFactory(CommonInterface::GetComputerSettings().task.task_type_default);
    *task_modified = true;
    dialog.SwitchToPropertiesPanel();
  }
}

inline void
TaskActionsPanel::OnDeclareClicked()
{
  const auto errors = active_task->CheckTask();
  if (IsError(errors)) {
    ShowMessageBox(getTaskValidationErrors(errors), _("Declare task"),
                MB_ICONEXCLAMATION);
    return;
  }

  const ComputerSettings &settings = CommonInterface::GetComputerSettings();
  Declaration decl(settings.logger, settings.plane, active_task.get());
  ExternalLogger::Declare(decl, data_components->waypoints->GetHome().get());
}

#ifdef HAVE_ZXING
inline void
TaskActionsPanel::OnShowQRCodeClicked() noexcept
{
  ShowTaskQRCode(*active_task);
}
#endif

/**
 * Open the camera, leaving this dialog open behind it.  The scan
 * reports back asynchronously, so closing here would throw away the
 * pilot's task if they then cancelled the scan.  A task that does
 * arrive is handed to this still-open dialog by
 * MainWindow::OnTaskReceived() via TaskManagerReceiveTask().
 */
inline void
TaskActionsPanel::OnScanQRCodeClicked() noexcept
{
  ScanTaskQRCode();
}

void
TaskActionsPanel::ReClick() noexcept
{
  dialog.TaskViewClicked();
}

void
TaskActionsPanel::AddAction(LiteIcon icon, Color color,
                            const char *title, const char *detail,
                            std::function<void()> callback,
                            bool enabled) noexcept
{
  const DialogLook &look = GetLook();
  const unsigned height =
    std::max(Layout::GetMaximumControlHeight() * 5 / 4,
             look.button.font->GetHeight() + look.small_font.GetHeight() +
             6 * Layout::GetTextPadding());

  AddButton(std::make_unique<LiteRowRenderer>(*look.button.font,
                                              look.small_font,
                                              *look.button.font,
                                              [=](LiteRow &row){
    row.title = title;
    row.detail = detail;
    row.icon = icon;
    row.icon_color = COLOR_WHITE;
    row.icon_background = enabled ? color : COLOR_LIGHT_GRAY;
    row.trailing = enabled
      ? LiteRow::Trailing::CHEVRON
      : LiteRow::Trailing::NONE;
    row.disabled = !enabled;
  }), height, std::move(callback));
}

void
TaskActionsPanel::Prepare([[maybe_unused]] ContainerWindow &_parent,
                          [[maybe_unused]] const PixelRect &rc) noexcept
{
  AddAction(LiteIcon::PLUS, Color(0x0e, 0x86, 0xc8), _("New Task"),
            _("Start again from an empty task"),
            [this](){ OnNewTaskClicked(); });
  /* cannot communicate with real devices in simulator mode */
  AddAction(LiteIcon::UPLOAD, Color(0xe0, 0x82, 0x0a), _("Declare"),
            is_simulator()
            ? _("Not available in simulator mode")
            : _("Send the task to the FLARM or logger"),
            [this](){ OnDeclareClicked(); }, !is_simulator());
  AddAction(LiteIcon::FOLDER, Color(0x16, 0x9a, 0x47), _("Browse"),
            _("Open, rename or delete a task"),
            [this](){ OnBrowseClicked(); });
  AddAction(LiteIcon::CHECK, COLOR_XCSOAR, _("Save"),
            _("Keep this task for another flight"),
            [this](){ SaveTask(); });

#ifdef HAVE_ZXING
  AddAction(LiteIcon::GRID, Color(0x5b, 0x6b, 0x82), _("Show QR Code"),
            _("Another pilot scans it to get your task"),
            [this](){ OnShowQRCodeClicked(); });
#endif

  if (HaveQRScanner())
    AddAction(LiteIcon::EYE, Color(0xb8, 0x2b, 0xc8), _("Scan QR Code"),
              _("Get the task of another pilot"),
              [this](){ OnScanQRCodeClicked(); });

  if (is_simulator())
    SetRowEnabled(DECLARE, false);
}
