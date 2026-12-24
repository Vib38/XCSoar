// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Widget/RowFormWidget.hpp"
#include "ui/canvas/Color.hpp"

#include <cstdint>
#include <functional>

enum class LiteIcon : uint8_t;

class TaskManagerDialog;
class TaskMiscPanel;
struct LiteRow;
class OrderedTask;

class TaskActionsPanel : public RowFormWidget {
  enum Controls {
    NEW_TASK,
    DECLARE,
    BROWSE,
    SAVE,
    PILOT_EVENT,
#ifdef HAVE_ZXING
    SHOW_QR_CODE,
#endif
#ifdef HAVE_HTTP
    SOARING_SCORING,
#endif
  };

  TaskManagerDialog &dialog;
  TaskMiscPanel &parent;

  std::unique_ptr<OrderedTask> &active_task;
  bool *task_modified;

public:
  TaskActionsPanel(TaskManagerDialog &_dialog, TaskMiscPanel &_parent,
                   std::unique_ptr<OrderedTask> &_active_task,
                   bool *_task_modified) noexcept;

private:
  void AddAction(LiteIcon icon, Color color,
                 const char *title, const char *detail,
                 std::function<void()> callback,
                 bool enabled=true) noexcept;

  /**
   * Add a row with the size of AddAction(), filled by @p fill on each
   * paint.
   */
  void AddActionRow(std::function<void(LiteRow &row)> fill,
                    std::function<void()> callback) noexcept;

  void SaveTask();

  void OnBrowseClicked();
  void OnNewTaskClicked();
  void OnDeclareClicked();
  void OnPilotEventClicked() noexcept;
#ifdef HAVE_ZXING
  void OnShowQRCodeClicked() noexcept;
#endif
  void OnScanQRCodeClicked() noexcept;

  /* virtual methods from class Widget */
  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override;
  void ReClick() noexcept override;
};
