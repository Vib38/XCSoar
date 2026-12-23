// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "TaskEditPanel.hpp"
#include "Internal.hpp"
#include "../TaskDialogs.hpp"
#include "../dlgTaskHelpers.hpp"
#include "Task/Summary.hpp"
#include "Dialogs/Message.hpp"
#include "Dialogs/Waypoint/WaypointDialogs.hpp"
#include "Screen/Layout.hpp"
#include "ui/event/KeyCode.hpp"
#include "Renderer/TwoTextRowsRenderer.hpp"
#include "Interface.hpp"
#include "Form/ButtonPanel.hpp"
#include "Widget/ButtonPanelWidget.hpp"
#include "Widget/ListWidget.hpp"
#include "Widget/TextWidget.hpp"
#include "Widget/TwoWidgets.hpp"
#include "Formatter/UserUnits.hpp"
#include "Formatter/AngleFormatter.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/canvas/Font.hpp"
#include "util/StaticString.hxx"
#include "Engine/Task/Ordered/OrderedTask.hpp"
#include "Engine/Task/Ordered/Points/StartPoint.hpp"
#include "Engine/Task/Ordered/Points/IntermediatePoint.hpp"
#include "Engine/Task/Factory/AbstractTaskFactory.hpp"
#include "Language/Language.hpp"
#include "Renderer/OZPreviewRenderer.hpp"
#include "Renderer/SymbolButtonRenderer.hpp"
#include "util/Macros.hpp"
#include "util/StringCompare.hxx"
#include "UIGlobals.hpp"
#include "Components.hpp"
#include "DataComponents.hpp"

#include <cassert>
#include <cstring>

class TaskEditPanel
  : public ListWidget {
  TaskManagerDialog &dialog;

  const TaskLook &task_look;
  const AirspaceLook &airspace_look;

  std::unique_ptr<OrderedTask> &ordered_task_pointer;
  OrderedTask *ordered_task;
  bool *task_modified;

  TextWidget &summary;

  ButtonPanelWidget *buttons_widget;
  Button *edit_button, *mutate_button;
  Button *down_button, *up_button;
  Button *reverse_button, *clear_all_button;

  TwoWidgets *two_widgets;

  TwoTextRowsRenderer row_renderer;

public:
  TaskEditPanel(TaskManagerDialog &_dialog,
                const TaskLook &_task_look, const AirspaceLook &_airspace_look,
                std::unique_ptr<OrderedTask> &_active_task, bool *_task_modified,
                TextWidget &_summary) noexcept
    :dialog(_dialog),
     task_look(_task_look), airspace_look(_airspace_look),
     ordered_task_pointer(_active_task), task_modified(_task_modified),
     summary(_summary), two_widgets(nullptr) {}

  void SetTwoWidgets(TwoWidgets &_two_widgets) {
    two_widgets = &_two_widgets;
  }

  void SetButtons(ButtonPanelWidget &_buttons) noexcept {
    buttons_widget = &_buttons;
  }

  void CreateButtons(ButtonPanel &buttons) noexcept;

  void UpdateButtons();

  void MoveUp();
  void MoveDown();

  void ReverseTask();
  void OnClearAllClicked();
  void OnEditTurnpointClicked();
  void EditTaskPoint(unsigned ItemIndex);
  void OnMakeFinish();

  /* virtual methods from Widget */
  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override;

  void ReClick() noexcept override;
  void Show(const PixelRect &rc) noexcept override;

protected:
  void RefreshView();

private:
  /* virtual methods from List::Handler */
  unsigned OnListResized() noexcept override {
    /* the size of the fonts follows the size of the window */
    const auto &look = UIGlobals::GetDialogLook();
    return row_renderer.CalculateLayout(*look.list.font_bold, look.small_font);
  }

  void OnPaintItem(Canvas &canvas, const PixelRect rc,
                   unsigned idx) noexcept override;
  void OnCursorMoved(unsigned index) noexcept override;
  bool CanActivateItem(unsigned index) const noexcept override;
  void OnActivateItem(unsigned index) noexcept override;

  bool ActivateOnTap(unsigned index) const noexcept override {
    /* "Add turnpoint" */
    return index >= ordered_task->TaskSize();
  }
};

void
TaskEditPanel::CreateButtons(ButtonPanel &buttons) noexcept
{
  edit_button = buttons.Add(_("Edit Point"),
                            [this](){ OnEditTurnpointClicked(); });
  up_button = buttons.Add(std::make_unique<SymbolButtonRenderer>(buttons.GetLook(), "^"),
                          [this](){ MoveUp(); });
  down_button = buttons.Add(std::make_unique<SymbolButtonRenderer>(buttons.GetLook(), "v"),
                            [this](){ MoveDown(); });
  mutate_button = buttons.Add(_("Make Finish"),
                              [this](){ OnMakeFinish(); });
  reverse_button = buttons.Add(_("Reverse"),
                               [this](){ ReverseTask(); });
  clear_all_button = buttons.Add(_("Clear All"),
                                 [this](){ OnClearAllClicked(); });

  buttons.EnableCursorSelection();
}

void
TaskEditPanel::UpdateButtons()
{
  const unsigned index = GetList().GetCursorIndex();

  /* the last row adds a point */
  edit_button->SetCaption(index < ordered_task->TaskSize()
                          ? _("Edit Point")
                          : C_("Button", "Add"));
  clear_all_button->SetEnabled(ordered_task->TaskSize() > 0);

  mutate_button->SetEnabled(ordered_task->TaskSize() >= 2 &&
                            index + 1 >= ordered_task->TaskSize() &&
                            !ordered_task->HasFinish());
  down_button->SetEnabled((int)index < ((int)(ordered_task->TaskSize()) - 1));
  up_button->SetEnabled(index > 0 && index < ordered_task->TaskSize());
  reverse_button->SetEnabled(ordered_task->TaskSize() >= 2);
}

void
TaskEditPanel::RefreshView()
{
  dialog.InvalidateTaskView();

  unsigned length = ordered_task->TaskSize();
  if (!ordered_task->IsFull())
    ++length;
  GetList().SetLength(length);
  GetList().Invalidate();

  UpdateButtons();

  {
    char text[300];
    OrderedTaskSummary(ordered_task, text, false);
    summary.SetText(text);
  }

  if (GetList().IsVisible() && two_widgets != nullptr)
    two_widgets->UpdateLayout();
}

void TaskEditPanel::ReverseTask()
{
  if (ordered_task->TaskSize() < 2)
    return;

  const unsigned start_index = 0;
  const unsigned finish_index = ordered_task->TaskSize() - 1;
  auto start_wp = ordered_task->GetTaskPoint(start_index).GetWaypointPtr();
  auto finish_wp = ordered_task->GetTaskPoint(finish_index).GetWaypointPtr();

  if (start_wp->location != finish_wp->location) {
    // swap start/finish TP if at different location but leave OZ type intact
    ordered_task->Relocate(start_index, std::move(finish_wp));
    ordered_task->Relocate(finish_index, std::move(start_wp));

    // remove optional start points
    while (ordered_task->HasOptionalStarts())
      ordered_task->RemoveOptionalStart(0);
  }

  // reverse intermediate TPs order keeping the OZ type with the respective TP
  unsigned length = ordered_task->TaskSize()-1;
  for (unsigned i = 1; i < length - 1; ++i) {
    const OrderedTaskPoint &otp = ordered_task->GetTaskPoint(length - 1);
    if (!ordered_task->GetFactory().Insert(otp, i, false))
      return;
    if (!ordered_task->GetFactory().Remove(length, false))
      return;
  }

  *task_modified = true;
  ordered_task->ClearName();
  ordered_task->GetFactory().CheckAddFinish();
  ordered_task->UpdateStatsGeometry();
  ordered_task->UpdateGeometry();
  RefreshView();
}

void
TaskEditPanel::OnClearAllClicked()
{
  if ((ordered_task->TaskSize() < 2) ||
      (ShowMessageBox(_("Clear all points?"), _("Task edit"),
                   MB_YESNO|MB_ICONQUESTION) == IDYES)) {

    ordered_task->RemoveAllPoints();
    ordered_task->ClearName();
    *task_modified = true;
    RefreshView();

    /* "Clear All" must not remain the highlighted button */
    buttons_widget->GetButtonPanel().SetSelectedIndex(0);
  }
}

void
TaskEditPanel::OnPaintItem(Canvas &canvas, const PixelRect rc,
                           unsigned DrawListIndex) noexcept
{
  assert(DrawListIndex <= ordered_task->TaskSize());

  const unsigned padding = Layout::GetTextPadding();
  const unsigned line_height = rc.GetHeight();

  char buffer[120];

  // Draw "Add turnpoint" label
  if (DrawListIndex == ordered_task->TaskSize()) {
    const Font &font = *UIGlobals::GetDialogLook().list.font_bold;
    const unsigned size = line_height * 5 / 8;
    const PixelPoint center{rc.left + int(line_height) / 2,
                            rc.GetCenter().y};
    FillLiteRoundRect(canvas, PixelRect::Centered(center, {size, size}),
                      size / 2, COLOR_XCSOAR);
    DrawLiteIcon(canvas, LiteIcon::PLUS, center, size * 3 / 5, COLOR_WHITE);

    canvas.Select(font);
    PixelRect add_rc = rc;
    add_rc.left += line_height + padding;
    canvas.DrawClippedText({add_rc.left,
                            center.y - int(font.GetHeight()) / 2},
                           add_rc, _("Add Turnpoint"));
    return;
  }

  const OrderedTaskPoint &tp = ordered_task->GetTaskPoint(DrawListIndex);
  GeoVector leg = tp.GetNominalLegVector();
  bool show_leg_info = leg.distance > 0.01;

  PixelRect text_rc = rc;
  text_rc.left += line_height + padding;

  if (show_leg_info) {
    // Draw leg distance
    const int x1 = row_renderer.DrawRightFirstRow(canvas, rc,
                                                  FormatUserDistanceSmart(leg.distance));

    // Draw leg bearing
    FormatBearing(buffer, ARRAY_SIZE(buffer), leg.bearing);
    const int x2 = row_renderer.DrawRightSecondRow(canvas, rc, buffer);

    text_rc.right = std::min(x1, x2);
  }

  // Draw details line
  OrderedTaskPointRadiusLabel(tp.GetObservationZone(), buffer);
  StaticString<200> detail;
  switch (tp.GetType()) {
  case TaskPointType::START:
    detail = C_("Lite task", "Start");
    break;

  case TaskPointType::FINISH:
    detail = C_("Lite task", "Finish");
    break;

  default:
    detail.Format("%s %u", _("Point"), DrawListIndex);
    break;
  }

  if (!StringIsEmpty(buffer)) {
    /* without room for all, leave out the shape: the icon shows it */
    const char *text = buffer;
    canvas.Select(UIGlobals::GetDialogLook().small_font);
    StaticString<200> full;
    full.Format("%s \u00b7 %s", detail.c_str(), text);
    if (const char *dash = strstr(buffer, " - ");
        dash != nullptr &&
        canvas.CalcTextWidth(full) + 2 * padding > text_rc.GetWidth())
      text = dash + 3;

    detail.AppendFormat(" \u00b7 %s", text);
  }

  row_renderer.DrawSecondRow(canvas, text_rc, detail);

  // Draw turnpoint name
  row_renderer.DrawFirstRow(canvas, text_rc,
                            tp.GetWaypointPtr()->name.c_str());

  // Draw icon
  const PixelPoint pt(rc.left + line_height / 2,
                      rc.top + line_height / 2);

  const unsigned radius = line_height / 2 - padding;
  OZPreviewRenderer::Draw(canvas, tp.GetObservationZone(),
                          pt, radius, task_look,
                          CommonInterface::GetMapSettings().airspace,
                          airspace_look);
}

void
TaskEditPanel::OnEditTurnpointClicked()
{
  EditTaskPoint(GetList().GetCursorIndex());
}

bool
TaskEditPanel::CanActivateItem([[maybe_unused]] unsigned index) const noexcept
{
  return true;
}

void
TaskEditPanel::EditTaskPoint(unsigned ItemIndex)
{
  if (ItemIndex < ordered_task->TaskSize()) {
    if (dlgTaskPointShowModal(*ordered_task, ItemIndex)) {
      *task_modified = true;
      ordered_task->ClearName();
      ordered_task->UpdateGeometry();
      RefreshView();
    }
  } else if (!ordered_task->IsFull()) {

    AbstractTaskFactory &factory = ordered_task->GetFactory();
    auto way_point =
      ShowWaypointListDialog(*data_components->waypoints,
                             ordered_task->TaskSize() > 0
                             ? ordered_task->GetPoint(ordered_task->TaskSize() - 1).GetLocation()
                             : CommonInterface::Basic().location,
                        ordered_task, ItemIndex);
    if (!way_point)
      return;

    auto point = ItemIndex == 0
      ? (std::unique_ptr<OrderedTaskPoint>)factory.CreateStart(std::move(way_point))
      : (std::unique_ptr<OrderedTaskPoint>)factory.CreateIntermediate(std::move(way_point));
    if (point == nullptr)
      return;

    if (factory.Append(*point, true)) {
      *task_modified = true;
      ordered_task->ClearName();
      ordered_task->UpdateGeometry();
      RefreshView();

      /* ready to add the next one */
      if (!ordered_task->IsFull())
        GetList().SetCursorIndex(ordered_task->TaskSize());
    }
  }
}

void
TaskEditPanel::OnActivateItem(unsigned index) noexcept
{
  EditTaskPoint(index);
}

void
TaskEditPanel::OnCursorMoved([[maybe_unused]] unsigned index) noexcept
{
  UpdateButtons();
}

void
TaskEditPanel::OnMakeFinish()
{
  ordered_task->UpdateStatsGeometry();
  if (ordered_task->GetFactory().CheckAddFinish())
    ordered_task->UpdateGeometry();

  RefreshView();
}

void
TaskEditPanel::MoveUp()
{
  unsigned index = GetList().GetCursorIndex();
  if (index == 0)
    return;

  if (!ordered_task->GetFactory().Swap(index - 1, true))
    return;

  GetList().SetCursorIndex(index - 1);
  *task_modified = true;
  ordered_task->ClearName();

  ordered_task->UpdateGeometry();
  RefreshView();
}

void
TaskEditPanel::MoveDown()
{
  unsigned index = GetList().GetCursorIndex();
  if (index >= ordered_task->TaskSize())
    return;

  if (!ordered_task->GetFactory().Swap(index, true))
    return;

  GetList().SetCursorIndex(index + 1);
  *task_modified = true;
  ordered_task->ClearName();

  ordered_task->UpdateGeometry();
  RefreshView();
}

void
TaskEditPanel::Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept
{
  const DialogLook &look = UIGlobals::GetDialogLook();

  CreateList(parent, look, rc,
             row_renderer.CalculateLayout(*look.list.font_bold,
                                          look.small_font));

  CreateButtons(buttons_widget->GetButtonPanel());

  ordered_task = ordered_task_pointer.get();
}

void
TaskEditPanel::ReClick() noexcept
{
  dialog.TaskViewClicked();
}

void
TaskEditPanel::Show(const PixelRect &rc) noexcept
{
  if (ordered_task != ordered_task_pointer.get()) {
    ordered_task = ordered_task_pointer.get();
    GetList().SetCursorIndex(0);
  }

  RefreshView();

  ListWidget::Show(rc);
}

std::unique_ptr<Widget>
CreateTaskEditPanel(TaskManagerDialog &dialog,
                    const TaskLook &task_look,
                    const AirspaceLook &airspace_look,
                    std::unique_ptr<OrderedTask> &active_task,
                    bool *task_modified) noexcept
{
  auto summary = std::make_unique<TextWidget>();
  auto widget = std::make_unique<TaskEditPanel>(dialog, task_look, airspace_look,
                                                active_task, task_modified,
                                                *summary);
  auto tw1 = std::make_unique<TwoWidgets>(std::move(widget),
                                          std::move(summary));

  auto &w = (TaskEditPanel &)tw1->GetFirst();
  w.SetTwoWidgets(*tw1);

  auto buttons = std::make_unique<ButtonPanelWidget>(std::move(tw1),
                                                     ButtonPanelWidget::Alignment::AUTO);

  w.SetButtons(*buttons);

  return buttons;
}
