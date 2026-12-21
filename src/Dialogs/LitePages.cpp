// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "LitePages.hpp"
#include "ActionInterface.hpp"
#include "BackendComponents.hpp"
#include "Components.hpp"
#include "DataComponents.hpp"
#include "Dialogs/Waypoint/GetWaypointReachability.hpp"
#include "Dialogs/Waypoint/WaypointDialogs.hpp"
#include "Dialogs/Waypoint/WaypointInfoWidget.hpp"
#include "Waypoint/WaypointFilter.hpp"
#include "Waypoint/WaypointList.hpp"
#include "Waypoint/WaypointListBuilder.hpp"
#include "Engine/Task/TaskManager.hpp"
#include "Engine/Task/Unordered/AlternateList.hpp"
#include "Waypoint/FieldDifficulty.hpp"
#include "Engine/Waypoint/Waypoint.hpp"
#include "Engine/Waypoint/Waypoints.hpp"
#include "Formatter/AngleFormatter.hpp"
#include <Message.hpp>
#include "Pan.hpp"
#include "Protection.hpp"
#include "Task/ProtectedTaskManager.hpp"
#include "Asset.hpp"
#include "Form/Button.hpp"
#include "Form/Form.hpp"
#include "Atmosphere/Temperature.hpp"
#include "Dialogs/InternalLink.hpp"
#include "Dialogs/Message.hpp"
#include "Dialogs/Error.hpp"
#include "Dialogs/LiteKeyboard.hpp"
#include "Dialogs/Task/TaskDialogs.hpp"
#include "Dialogs/Task/dlgTaskHelpers.hpp"
#include "Dialogs/Task/Manager/TaskListPanel.hpp"
#ifdef HAVE_ZXING
#include "Dialogs/Task/TaskQRCodeDialog.hpp"
#endif
#include "Engine/Task/Factory/AbstractTaskFactory.hpp"
#include "Engine/Task/ObservationZones/CylinderZone.hpp"
#include "Engine/Task/ObservationZones/KeyholeZone.hpp"
#include "Engine/Task/ObservationZones/LineSectorZone.hpp"
#include "Engine/Task/Ordered/OrderedTask.hpp"
#include "Engine/Task/Ordered/Points/OrderedTaskPoint.hpp"
#include "Engine/Task/Ordered/Points/StartPoint.hpp"
#include "Engine/Task/Ordered/Points/IntermediatePoint.hpp"
#include "LocalPath.hpp"
#include "Repository/FileType.hpp"
#include "Simulator.hpp"
#include "Task/QRScanner.hpp"
#include "Task/TaskStore.hpp"
#include "Task/TypeStrings.hpp"
#include "Task/ValidationErrorStrings.hpp"
#include "system/FileUtil.hpp"
#include "util/StringCompare.hxx"
#include "Dialogs/Weather/MosmixTemperature.hpp"
#include "Formatter/UserUnits.hpp"
#include "Session/SessionState.hpp"
#include "Weather/MOSMIX/AutoUpdate.hpp"
#include "time/BrokenDateTime.hpp"
#include "NMEA/Info.hpp"
#include "Input/InputEvents.hpp"
#include "Interface.hpp"
#include "UISettings.hpp"
#include "DisplayMode.hpp"
#include "InfoBoxes/InfoBoxSettings.hpp"
#include "InfoBoxes/Content/Factory.hpp"
#include "InfoBoxes/Panel/Panel.hpp"
#include "UIState.hpp"
#include "Language/Language.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Look/FontDescription.hpp"
#include "Menu/ButtonLabel.hpp"
#include "Menu/MenuData.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Screen/Layout.hpp"
#include "UIGlobals.hpp"
#include "Units/Units.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/canvas/TextFormat.hpp"
#include "ui/event/PeriodicTimer.hpp"
#include "Form/VScrollPanel.hpp"
#include "Audio/VarioGlue.hpp"
#include "Computer/GlideComputer.hpp"
#include "Device/Config.hpp"
#include "Device/Descriptor.hpp"
#include "Device/Features.hpp"
#include "Device/MultipleDevices.hpp"
#include "Device/Register.hpp"
#include "Dialogs/Dialogs.h"
#include "Dialogs/InfoBoxPicker.hpp"
#include "Dialogs/dlgInfoBoxAccess.hpp"
#include "Dialogs/DataManagement/ExportFlightsPanel.hpp"
#include "Dialogs/Settings/Panels/AudioConfigPanel.hpp"
#include "Dialogs/Settings/Panels/DisplayConfigPanel.hpp"
#include "Dialogs/Settings/Panels/SiteConfigPanel.hpp"
#include "Dialogs/Settings/Panels/UnitsConfigPanel.hpp"
#include "Dialogs/Traffic/TrafficDialogs.hpp"
#include "FLARM/Details.hpp"
#include "FlightStatistics.hpp"
#include "Formatter/GeoPointFormatter.hpp"
#include "InfoBoxes/InfoBoxManager.hpp"
#include "Look/Look.hpp"
#include "MainWindow.hpp"
#include "Profile/Keys.hpp"
#include "Profile/Profile.hpp"
#include "Units/Descriptor.hpp"
#include "Units/UnitsStore.hpp"
#include "UtilsSettings.hpp"
#include "Version.hpp"
#include "net/http/Features.hpp"
#ifdef HAVE_DOWNLOAD_MANAGER
#include "Dialogs/FileManager.hpp"
#endif
#include "ui/window/PaintWindow.hpp"


#include <algorithm>
#include <cmath>
#include <array>
#include <cstdint>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace {

/**
 * The title of a page, next to its back button.
 */
class LitePageTitle final : public PaintWindow {
  const Font &font;
  const char *const text;

public:
  LitePageTitle(const Font &_font, const char *_text) noexcept
    :font(_font), text(_text) {}

protected:
  void OnPaint(Canvas &canvas) noexcept override {
    canvas.SetBackgroundTransparent();
    canvas.Select(font);
    canvas.SetTextColor(HasColors() ? COLOR_TEXT : COLOR_BLACK);
    const PixelRect rc = GetClientRect();
    canvas.DrawClippedText({0, (int(rc.GetHeight()) -
                                int(font.GetHeight())) / 2},
                           rc, text);
  }
};

/**
 * A full-screen page of the XCSoar Lite menu: a back button with the
 * title, then a column of rows that scrolls when it does not fit.  A
 * row is a switch, a link to another dialog, a value with "-" and
 * "+" buttons, or a value to read only.
 */
class LitePage final : public WndForm, public VScrollPanelListener {
  struct Row {
    enum class Kind : uint8_t {
      CARD,
      /** a group title above cards: lower than a card */
      HEADER,
      /** #first and #second are "-" and "+" on the right of the card */
      STEPPER,
      /** #first and #second share the card, a track, half each */
      SEGMENTED,
      /** the card on the left half, #first on the right half */
      PAIR,
      /** #first is a square button at the right end of the card */
      BUTTON,
    };

    Button *card;
    Button *first = nullptr, *second = nullptr;
    std::function<bool()> visible;
    Kind kind = Kind::CARD;

    /** greys the card out while it returns false */
    std::function<bool()> enabled = nullptr;

    /** the height, in rows: more than one for a chart or a text */
    unsigned span = 1;
  };

  /** Space Grotesk, like the prototype's titles and values */
  Font number_font;

  Button back;
  LitePageTitle title;

  /** the rows scroll in here */
  std::unique_ptr<VScrollPanel> panel;

  /* the windows are created in reverse paint order: a window created
     later is drawn below the ones created before; a list, because a
     window must not move in memory */
  std::list<Button> buttons;
  std::vector<Row> rows;

  unsigned row_height = 0, section_height = 0;

  /** the row that gets the focus when the page opens */
  std::optional<unsigned> initial_focus;

  /** runs every second while the page is open */
  std::function<void()> on_timer;
  UI::PeriodicTimer timer{[this]{
    if (on_timer)
      on_timer();
    Refresh();
  }};

public:
  explicit LitePage(const char *_title) noexcept;

  /**
   * A row with a switch; @p toggle runs when it is touched.
   */
  void AddSwitch(LiteRowRenderer::Content content,
                 std::function<void()> toggle,
                 std::function<bool()> visible=nullptr) noexcept;

  void AddSwitch(const char *text, const char *detail,
                 std::function<bool()> get,
                 std::function<void()> toggle) noexcept {
    AddSwitch([text, detail, get](LiteRow &row){
      row.title = text;
      row.detail = detail;
      row.trailing = get()
        ? LiteRow::Trailing::SWITCH_ON
        : LiteRow::Trailing::SWITCH_OFF;
    }, std::move(toggle));
  }

  /**
   * A row that opens another dialog.
   */
  void AddLink(LiteRowRenderer::Content content,
               std::function<void()> action,
               std::function<bool()> visible=nullptr) noexcept;

  /**
   * A row that opens another page, with a small square button on the
   * right, e.g. "remove".
   */
  void AddLink(LiteRowRenderer::Content content,
               std::function<void()> action,
               LiteIcon button_icon,
               std::function<void()> button_action) noexcept;

  /**
   * A row with a value and "-" / "+" buttons.
   */
  void AddStepper(const char *text,
                  std::function<void(LiteRow &)> value,
                  std::function<void()> decrease,
                  std::function<void()> increase,
                  std::function<bool()> visible=nullptr) noexcept;

  /**
   * A row that shows a value and cannot be touched.
   *
   * @param visible hides the row while it returns false
   */
  void AddInfo(LiteRowRenderer::Content content,
               std::function<bool()> visible=nullptr) noexcept;

  /**
   * A group title, like the prototype's sections.
   */
  void AddHeader(const char *text) noexcept;

  /**
   * A group title that changes, e.g. with a distance.
   */
  void AddHeader(std::function<void(StaticString<64> &)> text) noexcept;

  /**
   * A choice between two options, like the prototype's segmented
   * control; @p is_second tells which one is chosen.
   */
  void AddSegmented(const char *first_label, const char *second_label,
                    std::function<bool()> is_second,
                    std::function<void(bool second)> choose) noexcept;

  /**
   * Two values side by side, like the prototype's statistics.
   */
  void AddInfoPair(LiteRowRenderer::Content left,
                   LiteRowRenderer::Content right) noexcept;

  /**
   * A card @p span rows high, drawn by @p draw inside its margins,
   * e.g. a chart or a paragraph; it cannot be touched.
   */
  void AddBlock(std::function<void(Canvas &, const PixelRect &)> draw,
                unsigned span) noexcept;

  /**
   * A card with a paragraph of text, which wraps.
   */
  void AddText(const char *text, unsigned span) noexcept;

  /**
   * A full-width button, like the prototype's actions below the
   * cards.
   *
   * @param enabled greys the button out while it returns false
   * @param visible hides the button while it returns false
   */
  void AddAction(const char *label, LiteIcon icon,
                 LiteTileRenderer::Style style,
                 std::function<void()> action,
                 std::function<bool()> enabled=nullptr,
                 std::function<bool()> visible=nullptr) noexcept;

  /**
   * The number of rows added so far; the index of the next one.
   */
  unsigned GetRowCount() const noexcept {
    return rows.size();
  }

  /**
   * Give the focus to this row when the page opens, if the device
   * has cursor keys: a page that is built again after a change keeps
   * the place of the pilot.
   */
  void SetInitialFocus(unsigned row) noexcept {
    initial_focus = row;
  }

  void SetTimer(std::function<void()> _on_timer) noexcept {
    on_timer = std::move(_on_timer);
  }

  int Run() noexcept {
    LayoutRows();
    timer.Schedule(std::chrono::seconds{1});
    const int result = ShowModal();
    timer.Cancel();
    return result;
  }

protected:
  /* virtual methods from class WndForm */
  void SetDefaultFocus() noexcept override {
    if (initial_focus && *initial_focus < rows.size() && HasCursorKeys() &&
        rows[*initial_focus].card->IsEnabled()) {
      SetFocus();
      rows[*initial_focus].card->SetFocus();
    } else
      WndForm::SetDefaultFocus();
  }

private:
  Button &AddButton(std::unique_ptr<ButtonRenderer> renderer,
                    std::function<void()> callback,
                    bool tab_stop=true) noexcept;

  Button &AddCard(LiteRowRenderer::Content content,
                  std::function<void()> callback,
                  unsigned right_margin=0) noexcept;

  /** a setting changed: redraw the rows, show or hide them */
  void Refresh() noexcept;

  unsigned GetStepperButtonWidth() const noexcept {
    return std::max(Layout::Scale(40u), Layout::GetMinimumControlHeight());
  }

  [[gnu::pure]]
  bool IsRowVisible(const Row &row) const noexcept {
    return !row.visible || row.visible();
  }

  void LayoutRows() noexcept;

  /** move the rows to the scroll position */
  void PlaceRows() noexcept;

  /* virtual methods from class VScrollPanelListener */
  void OnVScrollPanelChange() noexcept override {
    PlaceRows();
  }
};

LitePage::LitePage(const char *_title) noexcept
  :WndForm(UIGlobals::GetDialogLook()),
   title(number_font, _title)
{
  /* the prototype's 24 px titles and values on a 390 px wide phone:
     a sixteenth of the short edge, at most twice the dialog text */
  const unsigned text_height = Layout::FontScale(12);
  number_font.Load(FontDescription(std::min(text_height * 2u,
                                            Layout::min_screen_pixels / 16))
                   .WithBold().WithDigits());

  WndForm::Create(UIGlobals::GetMainWindow());
  SetFillsClient(true);

  const auto &look = GetLook();

  WindowStyle back_style;
  back_style.TabStop();
  using Style = LiteTileRenderer::Style;
  back.Create(client_area, {0, 0, 1, 1}, back_style,
              std::make_unique<LiteTileRenderer>(look.bold_font, "",
                                                 LiteIcon::BACK, COLOR_TEXT,
                                                 Style::LIGHT, true),
              MakeModalResultCallback(mrCancel));

  title.Create(client_area, {0, 0, 1, 1});

  WindowStyle panel_style;
  panel_style.ControlParent();
  panel = std::make_unique<VScrollPanel>(client_area, look,
                                         PixelRect{0, 0, 1, 1},
                                         panel_style, *this);

  client_layout_function = [this]{ LayoutRows(); };
}

Button &
LitePage::AddButton(std::unique_ptr<ButtonRenderer> renderer,
                    std::function<void()> callback, bool tab_stop) noexcept
{
  WindowStyle style;
  if (tab_stop)
    style.TabStop();

  return buttons.emplace_back(*panel, PixelRect{0, 0, 1, 1}, style,
                              std::move(renderer), std::move(callback));
}

Button &
LitePage::AddCard(LiteRowRenderer::Content content,
                  std::function<void()> callback,
                  unsigned right_margin) noexcept
{
  const auto &look = GetLook();
  const bool tab_stop = callback != nullptr;
  if (callback)
    callback = [this, callback]{ callback(); Refresh(); };

  return AddButton(std::make_unique<LiteRowRenderer>(look.bold_font,
                                                     look.small_font,
                                                     number_font,
                                                     std::move(content),
                                                     right_margin),
                   std::move(callback), tab_stop);
}

/**
 * Draws a group title of a #LitePage at the bottom of its row, in
 * line with the left edge of the cards.
 */
class LiteHeaderRenderer final : public ButtonRenderer {
  const Font &font;
  const std::function<void(StaticString<64> &)> content;

public:
  LiteHeaderRenderer(const Font &_font,
                     std::function<void(StaticString<64> &)> _content)
    noexcept
    :font(_font), content(std::move(_content)) {}

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState) const noexcept override {
    StaticString<64> text;
    text.clear();
    content(text);

    canvas.Select(font);
    canvas.SetBackgroundTransparent();
    canvas.SetTextColor(HasColors() ? COLOR_TEXT_SECONDARY : COLOR_BLACK);
    const int x = rc.left + Layout::Scale(4);
    canvas.DrawClippedText({x, rc.bottom - int(font.GetHeight())},
                           rc, text);
  }
};

void
LitePage::AddHeader(const char *text) noexcept
{
  AddHeader([text](StaticString<64> &dest){ dest = text; });
}

void
LitePage::AddHeader(std::function<void(StaticString<64> &)> text) noexcept
{
  Button &label =
    AddButton(std::make_unique<LiteHeaderRenderer>(GetLook()
                                                   .small_font_bold,
                                                   std::move(text)),
              nullptr, false);
  rows.push_back({&label, nullptr, nullptr, nullptr, Row::Kind::HEADER});
}

void
LitePage::AddSwitch(LiteRowRenderer::Content content,
                    std::function<void()> toggle,
                    std::function<bool()> visible) noexcept
{
  Button &card = AddCard(std::move(content), std::move(toggle));
  rows.push_back({&card, nullptr, nullptr, std::move(visible)});
}

void
LitePage::AddLink(LiteRowRenderer::Content content,
                  std::function<void()> action,
                  std::function<bool()> visible) noexcept
{
  Button &card = AddCard(std::move(content), std::move(action));
  rows.push_back({&card, nullptr, nullptr, std::move(visible)});
}

void
LitePage::AddLink(LiteRowRenderer::Content content,
                  std::function<void()> action,
                  LiteIcon button_icon,
                  std::function<void()> button_action) noexcept
{
  /* the button first, so it is drawn on the card */
  Button &button =
    AddButton(std::make_unique<LiteTileRenderer>(GetLook().bold_font, "",
                                                 button_icon, COLOR_TEXT,
                                                 LiteTileRenderer::Style::SOFT,
                                                 true),
              [this, button_action]{ button_action(); Refresh(); });

  const unsigned margin = GetStepperButtonWidth() +
    Layout::GetTextPadding();
  Button &card = AddCard(std::move(content), std::move(action), margin);
  rows.push_back({&card, &button, nullptr, nullptr, Row::Kind::BUTTON});
}

void
LitePage::AddInfo(LiteRowRenderer::Content content,
                  std::function<bool()> visible) noexcept
{
  auto localised = [content = std::move(content)](LiteRow &row){
    content(row);
    UseLanguageDecimalSeparator(row.value.buffer());
  };

  Button &card = AddCard(std::move(localised), nullptr);
  rows.push_back({&card, nullptr, nullptr, std::move(visible)});
}

void
LitePage::AddStepper(const char *text,
                     std::function<void(LiteRow &)> value,
                     std::function<void()> decrease,
                     std::function<void()> increase,
                     std::function<bool()> visible) noexcept
{
  const auto &look = GetLook();

  using Style = LiteTileRenderer::Style;

  /* the "-" and "+" buttons first, so they are drawn on the card */
  Button &minus =
    AddButton(std::make_unique<LiteTileRenderer>(look.heading1_font, "",
                                                 LiteIcon::MINUS, COLOR_TEXT,
                                                 Style::SOFT, true),
              [this, decrease]{ decrease(); Refresh(); });
  Button &plus =
    AddButton(std::make_unique<LiteTileRenderer>(look.heading1_font, "",
                                                 LiteIcon::PLUS, COLOR_WHITE,
                                                 Style::PRIMARY, true),
              [this, increase]{ increase(); Refresh(); });

  auto content = [text, value](LiteRow &row){
    row.title = text;
    value(row);
    UseLanguageDecimalSeparator(row.value.buffer());
  };

  const unsigned margin = 2 * GetStepperButtonWidth() +
    Layout::GetTextPadding();
  Button &card = AddCard(std::move(content), nullptr, margin);
  rows.push_back({&card, &minus, &plus, std::move(visible),
                  Row::Kind::STEPPER});
}

/**
 * Draws one option of a segmented row: white and raised when chosen.
 */
class LiteSegmentRenderer final : public ButtonRenderer {
  const Font &font;
  const char *const label;
  const std::function<bool()> chosen;

public:
  LiteSegmentRenderer(const Font &_font, const char *_label,
                      std::function<bool()> _chosen) noexcept
    :font(_font), label(_label), chosen(std::move(_chosen)) {}

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override {
    PixelRect segment = rc;
    segment.Grow(-int(Layout::Scale(3)));
    const unsigned radius = Layout::Scale(8);
    const bool selected = chosen();
    const bool colours = HasColors() && !IsDithered();

    if (state == ButtonState::FOCUSED && colours) {
      PixelRect ring = segment;
      ring.Grow(int(Layout::Scale(2)));
      FillLiteRoundRect(canvas, ring, radius + Layout::Scale(2),
                        Color(0x25, 0x63, 0xeb));
    }

    if (selected || state == ButtonState::FOCUSED) {
      if (colours)
        FillLiteRoundRect(canvas, segment, radius, COLOR_WHITE);
      else {
        const Pen pen(Layout::ScalePenWidth(selected ? 3 : 1),
                      COLOR_BLACK);
        canvas.Select(pen);
        canvas.SelectWhiteBrush();
        canvas.DrawRoundRectangle(segment, {radius * 2, radius * 2});
      }
    }

    canvas.Select(font);
    canvas.SetBackgroundTransparent();
    canvas.SetTextColor(colours ? COLOR_TEXT : COLOR_BLACK);
    const PixelSize size = canvas.CalcTextSize(label);
    canvas.DrawClippedText(segment.CenteredTopLeft(size), segment, label);
  }
};

/**
 * Draws the grey track of a segmented row.
 */
class LiteTrackRenderer final : public ButtonRenderer {
public:
  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState) const noexcept override {
    PixelRect track = rc;
    track.Grow(-int(Layout::Scale(3)));
    const unsigned radius = Layout::Scale(10);
    if (HasColors() && !IsDithered())
      FillLiteRoundRect(canvas, track, radius, COLOR_SEPARATOR);
    else {
      const Pen pen(Layout::ScalePenWidth(1), COLOR_BLACK);
      canvas.Select(pen);
      canvas.SelectWhiteBrush();
      canvas.DrawRoundRectangle(track, {radius * 2, radius * 2});
    }
  }
};

void
LitePage::AddSegmented(const char *first_label, const char *second_label,
                       std::function<bool()> is_second,
                       std::function<void(bool second)> choose) noexcept
{
  const Font &font = GetLook().bold_font;

  /* the options first, so they are drawn on the track */
  Button &first =
    AddButton(std::make_unique<LiteSegmentRenderer>(font, first_label,
                                                    [is_second]{
                                                      return !is_second();
                                                    }),
              [this, choose]{ choose(false); Refresh(); });
  Button &second =
    AddButton(std::make_unique<LiteSegmentRenderer>(font, second_label,
                                                    is_second),
              [this, choose]{ choose(true); Refresh(); });
  Button &track = AddButton(std::make_unique<LiteTrackRenderer>(),
                            nullptr, false);
  rows.push_back({&track, &first, &second, nullptr,
                  Row::Kind::SEGMENTED});
}

void
LitePage::AddInfoPair(LiteRowRenderer::Content left,
                      LiteRowRenderer::Content right) noexcept
{
  auto localised = [](LiteRowRenderer::Content content){
    return [content = std::move(content)](LiteRow &row){
      content(row);
      UseLanguageDecimalSeparator(row.value.buffer());
    };
  };

  Button &right_card = AddCard(localised(std::move(right)), nullptr);
  Button &left_card = AddCard(localised(std::move(left)), nullptr);
  rows.push_back({&left_card, &right_card, nullptr, nullptr,
                  Row::Kind::PAIR});
}

void
LitePage::AddAction(const char *label, LiteIcon icon,
                    LiteTileRenderer::Style style,
                    std::function<void()> action,
                    std::function<bool()> enabled,
                    std::function<bool()> visible) noexcept
{
  using Style = LiteTileRenderer::Style;
  const Color icon_color = style == Style::PRIMARY || style == Style::DARK
    ? COLOR_WHITE
    : COLOR_TEXT;
  Button &button =
    AddButton(std::make_unique<LiteTileRenderer>(GetLook().bold_font,
                                                 label, icon, icon_color,
                                                 style, true),
              [this, action]{ action(); Refresh(); });
  rows.push_back({&button, nullptr, nullptr, std::move(visible),
                  Row::Kind::CARD, std::move(enabled)});
}

/**
 * Draws a card of a #LitePage and lets a function draw its content.
 */
class LiteBlockRenderer final : public ButtonRenderer {
  const Font &font;
  const std::function<void(Canvas &, const PixelRect &)> draw;

public:
  LiteBlockRenderer(const Font &_font,
                    std::function<void(Canvas &, const PixelRect &)> _draw)
    noexcept
    :font(_font), draw(std::move(_draw)) {}

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override {
    /* an empty row: only the card */
    DrawLiteRow(canvas, rc, LiteRow{}, state, font, font, font);

    PixelRect inner = rc;
    inner.left += GetLiteRowContentInset();
    inner.right -= GetLiteRowContentInset();
    inner.top += GetLiteRowContentInset() / 2 + Layout::GetTextPadding();
    inner.bottom -= GetLiteRowContentInset() / 2 + Layout::GetTextPadding();
    draw(canvas, inner);
  }
};

void
LitePage::AddBlock(std::function<void(Canvas &, const PixelRect &)> draw,
                   unsigned span) noexcept
{
  Button &card =
    AddButton(std::make_unique<LiteBlockRenderer>(GetLook().text_font,
                                                  std::move(draw)),
              nullptr, false);
  rows.push_back({&card, nullptr, nullptr, nullptr, Row::Kind::CARD,
                  nullptr, std::max(span, 1u)});
}

void
LitePage::AddText(const char *text, unsigned span) noexcept
{
  const Font &font = GetLook().text_font;
  AddBlock([text, &font](Canvas &canvas, const PixelRect &rc){
    canvas.Select(font);
    canvas.SetBackgroundTransparent();
    canvas.SetTextColor(HasColors() ? COLOR_TEXT : COLOR_BLACK);
    canvas.DrawFormattedText(rc, text, DT_LEFT);
  }, span);
}

void
LitePage::Refresh() noexcept
{
  bool layout_changed = false;
  for (auto &row : rows) {
    if (row.enabled)
      row.card->SetEnabled(row.enabled());

    if (IsRowVisible(row) != row.card->IsVisible())
      layout_changed = true;
    else
      row.card->Invalidate();
  }

  if (layout_changed)
    LayoutRows();
}

void
LitePage::LayoutRows() noexcept
{
  const PixelRect rc = client_area.GetClientRect();
  const int margin = Layout::Scale(8);
  const int left = rc.left + margin, right = rc.right - margin;

  /* the back button and the title */
  /* the prototype's 52 px back button */
  const unsigned header_height = std::max(Layout::Scale(36u),
                                          Layout::GetMinimumControlHeight());
  const int header_top = rc.top + margin;
  const int header_bottom = header_top + int(header_height);
  back.Move({left, header_top, left + int(header_height), header_bottom});
  title.Move({left + int(header_height) + 2 * margin, header_top,
              right, header_bottom});

  const PixelRect body_rc{left, header_bottom + margin,
                          right, rc.bottom - margin};

  panel->Move(body_rc);

  unsigned n_cards = 0, n_headers = 0;
  for (const auto &row : rows)
    if (row.kind == Row::Kind::HEADER)
      ++n_headers;
    else if (IsRowVisible(row))
      n_cards += row.span;

  if (n_cards == 0)
    return;

  /* a section title: its text and the gap above it */
  section_height = GetLook().small_font_bold.GetHeight() + Layout::Scale(8);

  /* as high as the prototype's cards where they fit; lower down to
     a comfortable touch target; then the column scrolls */
  const unsigned headers_height = n_headers * section_height;
  const unsigned available = body_rc.GetHeight() > headers_height
    ? body_rc.GetHeight() - headers_height
    : 0;
  const unsigned min_height = std::max(Layout::Scale(40u),
                                       Layout::GetMinimumControlHeight());
  /* the prototype's cards: 64 px, 10 px apart */
  const unsigned max_height = std::max(Layout::Scale(48u), min_height);
  row_height = std::clamp(available / n_cards, min_height, max_height);

  panel->SetVirtualHeight(n_cards * row_height + headers_height);
  PlaceRows();
}

void
LitePage::PlaceRows() noexcept
{
  if (row_height == 0)
    /* the panel reports a scroll before the first LayoutRows() */
    return;

  const PixelRect rc = panel->GetVirtualRect();
  const unsigned button_width = GetStepperButtonWidth();
  const int button_gap = Layout::Scale(3);

  int y = rc.top;
  for (auto &row : rows) {
    const bool visible = IsRowVisible(row);
    row.card->SetVisible(visible);
    if (row.first != nullptr)
      row.first->SetVisible(visible);
    if (row.second != nullptr)
      row.second->SetVisible(visible);

    if (!visible)
      continue;

    if (row.enabled)
      row.card->SetEnabled(row.enabled());

    const int bottom = y + int(row.kind == Row::Kind::HEADER
                               ? section_height
                               : row.span * row_height);
    const int middle = (rc.left + rc.right) / 2;

    switch (row.kind) {
    case Row::Kind::CARD:
    case Row::Kind::HEADER:
      row.card->Move({rc.left, y, rc.right, bottom});
      break;

    case Row::Kind::STEPPER: {
      row.card->Move({rc.left, y, rc.right, bottom});

      /* the "+" tile ends where a switch or a chevron ends */
      const int plus_right = rc.right - int(GetLiteRowContentInset()) +
        int(GetLiteTileInset());
      const int plus_left = plus_right - int(button_width);
      const int minus_left = plus_left - int(button_width);
      row.second->Move({plus_left, y + button_gap,
                        plus_right, bottom - button_gap});
      row.first->Move({minus_left, y + button_gap,
                       plus_left, bottom - button_gap});
      break;
    }

    case Row::Kind::SEGMENTED: {
      row.card->Move({rc.left, y, rc.right, bottom});
      const int inset = Layout::Scale(3);
      row.first->Move({rc.left + inset, y + inset,
                       middle, bottom - inset});
      row.second->Move({middle, y + inset,
                        rc.right - inset, bottom - inset});
      break;
    }

    case Row::Kind::PAIR:
      row.card->Move({rc.left, y, middle, bottom});
      row.first->Move({middle, y, rc.right, bottom});
      break;

    case Row::Kind::BUTTON: {
      row.card->Move({rc.left, y, rc.right, bottom});

      /* where the "+" of a stepper is */
      const int right = rc.right - int(GetLiteRowContentInset()) +
        int(GetLiteTileInset());
      row.first->Move({right - int(button_width), y + button_gap,
                       right, bottom - button_gap});
      break;
    }
    }

    y = bottom;
  }
}

/**
 * The groups of the "More" list.
 */
enum class FunctionGroup : uint8_t {
  FLIGHT,
  NAVIGATION,
  MAP,
  AIRSPACE,
  INFO,
  SYSTEM,
  OTHER,
};

static constexpr const char *function_group_names[] = {
  NC_("Lite menu", "Flight"),
  NC_("Lite menu", "Navigation"),
  NC_("Lite menu", "Map"),
  NC_("Lite menu", "Airspace and traffic"),
  NC_("Lite menu", "Information"),
  NC_("Lite menu", "System"),
  NC_("Lite menu", "Other"),
};

/**
 * The group of an entry of the "RemoteStick" menu, by its location
 * in Data/Input/default.xci.  A location that file does not use (a
 * custom input file) goes to "Other".
 */
[[gnu::const]]
static FunctionGroup
GetFunctionGroup(unsigned location) noexcept
{
  switch (location) {
  case 1: case 2: case 16: case 17: case 19: case 29: case 36: case 37:
  case 43:
    return FunctionGroup::FLIGHT;

  case 6: case 12: case 13: case 14: case 15: case 18: case 22: case 23:
  case 27:
    return FunctionGroup::NAVIGATION;

  case 7: case 8: case 9: case 10: case 11: case 20: case 21: case 30:
  case 42: case 45: case 46:
    return FunctionGroup::MAP;

  case 4: case 24: case 25: case 28: case 35:
    return FunctionGroup::AIRSPACE;

  case 26: case 31: case 32: case 33: case 34: case 41:
    return FunctionGroup::INFO;

  case 3: case 5: case 38: case 39: case 40: case 44:
    return FunctionGroup::SYSTEM;

  default:
    return FunctionGroup::OTHER;
  }
}

} // anonymous namespace

/**
 * Every function of a menu as cards that scroll, in groups; a label
 * with two lines ("Trail\nShort") shows the second one as the
 * detail.
 */
int
ShowLiteFunctionList(const Menu &menu) noexcept
{
  struct Function {
    LiteRow row;
    unsigned event;
  };

  std::array<std::vector<Function>, std::size(function_group_names)> groups;

  for (unsigned i = 0; i < menu.MAX_ITEMS; ++i) {
    const auto &menu_item = menu[i];
    if (!menu_item.IsDefined())
      continue;

    char buffer[100];
    const auto expanded =
      ButtonLabel::Expand(menu_item.label, std::span{buffer});
    if (!expanded.visible || expanded.text == nullptr ||
        *expanded.text == '\0')
      continue;

    Function function;
    function.event = menu_item.event;
    function.row.disabled = !expanded.enabled;

    const std::string_view text{expanded.text};
    const auto newline = text.find('\n');
    if (newline == text.npos)
      function.row.title = text;
    else {
      function.row.title = text.substr(0, newline);
      function.row.detail = text.substr(newline + 1);
    }

    groups[unsigned(GetFunctionGroup(i))].push_back(function);
  }

  LitePage page(C_("Lite menu", "All functions"));
  int chosen_event = -1;

  for (unsigned g = 0; g < groups.size(); ++g) {
    if (groups[g].empty())
      continue;

    page.AddHeader(C_("Lite menu", function_group_names[g]));

    for (const auto &function : groups[g]) {
      const LiteRow row = function.row;
      const unsigned event = function.event;
      page.AddLink([row](LiteRow &dest){ dest = row; },
                   row.disabled
                   ? std::function<void()>{}
                   : [&page, &chosen_event, event]{
                       chosen_event = event;
                       page.SetModalResult(mrOK);
                     });
    }
  }

  if (page.Run() != mrOK)
    return -1;
  return chosen_event;
}

/**
 * Does the InfoBox set follow the phase of the flight (circling,
 * cruise, final glide)?
 */
[[gnu::pure]]
static bool
IsAutomaticInfoBoxSet(const UIState &ui_state) noexcept
{
  return !ui_state.auxiliary_enabled &&
    ui_state.force_display_mode == DisplayMode::NONE;
}

/**
 * The first InfoBoxes of a set, e.g. "Vario, Alt GPS, ...": what the
 * pilot sees at the top of the screen.
 */
static void
FormatInfoBoxSetContents(LiteRow &row, unsigned panel_index) noexcept
{
  const auto &panel =
    CommonInterface::GetUISettings().info_boxes.panels[panel_index];

  row.detail.clear();
  for (unsigned i = 0; i < 4; ++i) {
    const char *caption = InfoBoxFactory::GetCaption(panel.contents[i]);
    if (caption == nullptr)
      continue;

    if (!row.detail.empty())
      row.detail.append(", ");
    row.detail.append(gettext(caption));
  }
}

/**
 * Choose the InfoBox set: automatic, by the phase of the flight, or
 * one held whatever the phase (the "force" events of the menu).
 */
static void
ShowLiteInfoBoxSetsPage() noexcept
{
  LitePage page(C_("Lite menu", "InfoBox sets"));

  page.AddLink([](LiteRow &row){
    row.title = _("Automatic");
    row.detail = C_("Lite menu", "Follows the phase of the flight");
    row.icon = LiteIcon::GRID;
    row.icon_color = Color(0x0f, 0x76, 0x6e);
    row.icon_background = Color(0xd5, 0xf0, 0xee);
    if (IsAutomaticInfoBoxSet(CommonInterface::GetUIState()))
      row.trailing = LiteRow::Trailing::CHECK;
  }, []{
    CommonInterface::SetUIState().auxiliary_enabled = false;
    InputEvents::eventUserDisplayModeForce("unforce");
  });

  static constexpr struct {
    unsigned panel;
    DisplayMode mode;
    const char *event;
  } sets[] = {
    {InfoBoxSettings::PANEL_CIRCLING, DisplayMode::CIRCLING, "forceclimb"},
    {InfoBoxSettings::PANEL_CRUISE, DisplayMode::CRUISE, "forcecruise"},
    {InfoBoxSettings::PANEL_FINAL_GLIDE, DisplayMode::FINAL_GLIDE,
     "forcefinal"},
  };

  for (const auto &set : sets)
    page.AddLink([&set](LiteRow &row){
      const UIState &ui_state = CommonInterface::GetUIState();
      row.title = gettext(CommonInterface::GetUISettings().info_boxes
                          .panels[set.panel].name);
      FormatInfoBoxSetContents(row, set.panel);
      row.icon = LiteIcon::GRID;
      row.icon_color = Color(0x0f, 0x76, 0x6e);
      row.icon_background = Color(0xd5, 0xf0, 0xee);
      if (!ui_state.auxiliary_enabled &&
          ui_state.force_display_mode == set.mode)
        row.trailing = LiteRow::Trailing::CHECK;
    }, [&set]{
      CommonInterface::SetUIState().auxiliary_enabled = false;
      InputEvents::eventUserDisplayModeForce(set.event);
    });

  page.Run();
}

void
ShowLiteDisplayPage() noexcept
{
  LitePage page(C_("Lite menu", "Display"));

  page.AddSwitch(C_("Lite menu", "Terrain"),
                 C_("Lite menu", "Colours of the relief"),
                 []{
                   return CommonInterface::GetMapSettings().terrain.enable;
                 },
                 []{
                   auto &settings = CommonInterface::SetMapSettings();
                   settings.terrain.enable = !settings.terrain.enable;
                   ActionInterface::SendMapSettings(true);
                 });

  page.AddSwitch(C_("Lite menu", "Topography"),
                 C_("Lite menu", "Roads, towns and rivers"),
                 []{
                   return CommonInterface::GetMapSettings()
                     .topography_enabled;
                 },
                 []{
                   auto &settings = CommonInterface::SetMapSettings();
                   settings.topography_enabled = !settings.topography_enabled;
                   ActionInterface::SendMapSettings(true);
                 });

  page.AddSwitch(C_("Lite menu", "Airspace"),
                 C_("Lite menu", "Zones and warnings on the map"),
                 []{
                   return CommonInterface::GetMapSettings().airspace.enable;
                 },
                 []{
                   auto &settings = CommonInterface::SetMapSettings();
                   settings.airspace.enable = !settings.airspace.enable;
                   ActionInterface::SendMapSettings(true);
                 });

  page.AddSwitch(C_("Lite menu", "Trail"),
                 C_("Lite menu", "Coloured by the vario"),
                 []{
                   return CommonInterface::GetMapSettings().trail.length !=
                     TrailSettings::Length::OFF;
                 },
                 []{
                   const bool on =
                     CommonInterface::GetMapSettings().trail.length !=
                     TrailSettings::Length::OFF;
                   InputEvents::eventSnailTrail(on ? "off" : "long");
                 });

  page.AddSwitch(C_("Lite menu", "Field names"),
                 C_("Lite menu", "With the arrival height"),
                 []{
                   return CommonInterface::GetMapSettings()
                     .waypoint.label_selection !=
                     WaypointRendererSettings::LabelSelection::NONE;
                 },
                 []{
                   const bool on = CommonInterface::GetMapSettings()
                     .waypoint.label_selection !=
                     WaypointRendererSettings::LabelSelection::NONE;
                   InputEvents::eventDeclutterLabels(on
                                                     ? "none"
                                                     : "task+landables");
                 });

  page.AddSwitch(C_("Lite menu", "Distance rings"),
                 C_("Lite menu", "Around the glider"),
                 []{
                   return CommonInterface::GetMapSettings()
                     .distance_rings_enabled;
                 },
                 []{ InputEvents::eventDistanceRings("toggle"); });

  page.AddSwitch(C_("Lite menu", "Auto zoom"),
                 C_("Lite menu", "Follows the next waypoint"),
                 []{
                   return CommonInterface::GetMapSettings()
                     .auto_zoom_enabled;
                 },
                 []{
                   const bool on =
                     CommonInterface::GetMapSettings().auto_zoom_enabled;
                   InputEvents::eventZoom(on ? "auto off" : "auto on");
                 });

  page.AddLink([](LiteRow &row){
    const UIState &ui_state = CommonInterface::GetUIState();
    const char *name = gettext(CommonInterface::GetUISettings().info_boxes
                               .panels[ui_state.panel_index].name);
    row.title = C_("Lite menu", "InfoBox sets");
    if (IsAutomaticInfoBoxSet(ui_state))
      row.detail.Format(C_("Lite menu", "Active: %s (automatic)"), name);
    else
      row.detail.Format(C_("Lite menu", "Active: %s"), name);
    row.trailing = LiteRow::Trailing::CHEVRON;
    row.icon = LiteIcon::GRID;
    row.icon_color = Color(0x0f, 0x76, 0x6e);
    row.icon_background = Color(0xd5, 0xf0, 0xee);
  }, ShowLiteInfoBoxSetsPage);

  page.AddLink([](LiteRow &row){
    row.title = C_("Lite menu", "All map settings");
    row.detail = C_("Lite menu", "Configuration");
    row.trailing = LiteRow::Trailing::CHEVRON;
    row.icon = LiteIcon::GEAR;
    row.icon_color = Color(0x33, 0x41, 0x55);
    row.icon_background = Color(0xd5, 0xf0, 0xee);
  }, []{ InputEvents::eventSetup("System"); });

  page.Run();
}

static const GlidePolar &
GetGlidePolar() noexcept
{
  return CommonInterface::GetComputerSettings().polar.glide_polar_task;
}

/**
 * Record a change of the polar in the session file, so a restart in
 * flight offers it again (like the flight setup dialogue).
 */
static void
FlushSession() noexcept
{
  Session::Flush();
}

/**
 * The altitude above QNH from the barometer, as the flight setup
 * dialogue shows it below the QNH.
 */
static std::optional<double>
GetQNHAltitude() noexcept
{
  const NMEAInfo &basic = CommonInterface::Basic();
  const auto &settings = CommonInterface::GetComputerSettings();

  if (basic.pressure_altitude_available && settings.pressure_available)
    return settings.pressure.PressureAltitudeToQNHAltitude(
      basic.pressure_altitude);

  if (basic.baro_altitude_available)
    return basic.baro_altitude;

  return std::nullopt;
}

/**
 * Change the maximum temperature by hand: the forecast no longer
 * overwrites it today.
 */
static void
SetMaxTemperatureByHand(double delta_user) noexcept
{
  auto &settings = CommonInterface::SetComputerSettings();
  const double user = settings.forecast_temperature.ToUser() + delta_user;
  settings.forecast_temperature =
    Temperature::FromUser(std::clamp(user,
                                     Temperature::FromCelsius(-50).ToUser(),
                                     Temperature::FromCelsius(60).ToUser()));

  if (const BrokenDate today = BrokenDateTime::NowUTC();
      today.IsPlausible())
    MOSMIX::RememberManualEntry(today);
}

static void
ToggleBallastDump() noexcept
{
  const auto &settings = CommonInterface::GetComputerSettings();
  const bool active = !settings.polar.ballast_timer_active;

  if (active && settings.plane.dump_time == 0) {
    /* the same question as the flight setup dialogue */
    if (ShowMessageBox(_("Ballast dump time is 0 in plane profile.\n"
                         "Open Plane configuration now?"),
                       _("Flight Setup"),
                       MB_YESNO | MB_ICONEXCLAMATION) == IDYES)
      HandleInternalLink("xcsoar://config/planes");
    return;
  }

  ActionInterface::SetBallastDump(active);
}

static void
AddLiteQnhRow(LitePage &page) noexcept
{
  page.AddStepper(_("QNH"),
                  [](LiteRow &row){
                    FormatUserPressure(
                      CommonInterface::GetComputerSettings().pressure,
                      row.value.buffer());
                  },
                  []{
                    const auto qnh =
                      CommonInterface::GetComputerSettings().pressure;
                    ActionInterface::SetQNH(Units::FromUserPressure(
                      Units::ToUserPressure(qnh) - GetUserPressureStep()));
                  },
                  []{
                    const auto qnh =
                      CommonInterface::GetComputerSettings().pressure;
                    ActionInterface::SetQNH(Units::FromUserPressure(
                      Units::ToUserPressure(qnh) + GetUserPressureStep()));
                  });
}

static void
AddLiteMacCreadyRows(LitePage &page) noexcept
{
  page.AddStepper(_("MacCready"),
                  [](LiteRow &row){
                    FormatUserVerticalSpeed(GetGlidePolar().GetMC(),
                                            row.value.buffer(), true, false);
                  },
                  []{ InputEvents::eventMacCready("down"); },
                  []{ InputEvents::eventMacCready("up"); });

  page.AddSwitch(C_("Lite menu", "Auto MacCready"),
                 C_("Lite menu", "Adjusted from the thermals"),
                 []{
                   return CommonInterface::GetComputerSettings()
                     .task.auto_mc;
                 },
                 []{ InputEvents::eventMacCready("auto toggle"); });
}

void
ShowLiteGliderPage() noexcept
{
  LitePage page(C_("Lite menu", "Glider and flight"));

  page.AddLink([](LiteRow &row){
    const auto &plane = CommonInterface::GetComputerSettings().plane;
    row.title = plane.polar_name.empty()
      ? C_("Lite menu", "Glider")
      : plane.polar_name.c_str();
    if (!plane.registration.empty())
      row.detail.Format("%s - %s", plane.registration.c_str(),
                        C_("Lite menu", "Change glider"));
    else
      row.detail = C_("Lite menu", "Change glider");
    row.trailing = LiteRow::Trailing::CHEVRON;
    /* the colours of the menu's glider tile */
    row.icon = LiteIcon::GLIDER;
    row.icon_color = Color(0x08, 0x91, 0xb2);
    row.icon_background = Color(0xcf, 0xfa, 0xfe);
  }, []{ InputEvents::eventSetup("Plane"); });

  page.AddStepper(_("Crew"),
                  [](LiteRow &row){
                    FormatUserMass(GetGlidePolar().GetCrewMass(),
                                   row.value.buffer());
                  },
                  []{
                    const double crew = GetGlidePolar().GetCrewMass();
                    ActionInterface::SetCrewMass(std::max(crew - 5, 0.));
                    FlushSession();
                  },
                  []{
                    const double crew = GetGlidePolar().GetCrewMass();
                    ActionInterface::SetCrewMass(std::min(crew + 5, 300.));
                    FlushSession();
                  });

  const auto ballastable = []{ return GetGlidePolar().IsBallastable(); };

  page.AddStepper(_("Ballast"),
                  [](LiteRow &row){
                    row.value.Format("%.0f L",
                                     GetGlidePolar().GetBallastLitres());
                  },
                  []{
                    const double l = GetGlidePolar().GetBallastLitres();
                    ActionInterface::SetBallastLitres(std::max(l - 5, 0.));
                    FlushSession();
                  },
                  []{
                    const auto &polar = GetGlidePolar();
                    /* the flight setup dialogue's ceiling */
                    double max = polar.GetMaxBallast();
                    if (max < 5)
                      max = 400;
                    ActionInterface::SetBallastLitres(
                      std::min(polar.GetBallastLitres() + 5, max));
                    FlushSession();
                  },
                  ballastable);

  page.AddSwitch([](LiteRow &row){
    const bool active =
      CommonInterface::GetComputerSettings().polar.ballast_timer_active;
    row.title = C_("Lite menu", "Dump ballast");
    row.detail = active
      ? C_("Lite menu", "Dumping")
      : C_("Lite menu", "At the dump rate of the plane profile");
    row.trailing = active
      ? LiteRow::Trailing::SWITCH_ON
      : LiteRow::Trailing::SWITCH_OFF;
    row.disabled = !GetGlidePolar().HasBallast() && !active;
  }, ToggleBallastDump, ballastable);

  page.AddInfo([](LiteRow &row){
    const auto &polar = GetGlidePolar();
    row.title = _("Wing loading");
    FormatUserWingLoading(polar.GetWingLoading(), row.value.buffer(),
                          row.value.capacity());
    if (CommonInterface::GetComputerSettings().plane
        .IsOverMaxTakeoffMass(polar.GetTotalMass())) {
      /* red, and said in words: above the maximum take-off mass */
      row.warning = true;
      row.detail = C_("Lite menu", "Above the maximum take-off mass");
    }
  }, []{ return GetGlidePolar().GetWingLoading() > 0; });

  /* bugs as the loss of performance: 0 % is a clean glider */
  page.AddStepper(_("Bugs"),
                  [](LiteRow &row){
                    const double bugs =
                      CommonInterface::GetComputerSettings().polar.bugs;
                    row.value.Format("%.0f %%", (1 - bugs) * 100);
                  },
                  []{
                    const double bugs =
                      CommonInterface::GetComputerSettings().polar.bugs;
                    ActionInterface::SetBugs(std::min(bugs + 0.05, 1.));
                    FlushSession();
                  },
                  []{
                    const double bugs =
                      CommonInterface::GetComputerSettings().polar.bugs;
                    ActionInterface::SetBugs(std::max(bugs - 0.05, 0.5));
                    FlushSession();
                  });

  AddLiteQnhRow(page);

  page.AddInfo([](LiteRow &row){
    row.title = _("Altitude");
    if (const auto altitude = GetQNHAltitude())
      FormatUserAltitude(*altitude, row.value.buffer());
  }, []{ return GetQNHAltitude().has_value(); });

  /* the forecast fills in the maximum temperature, as in the flight
     setup dialogue, unless the pilot changes it first */
  auto forecast = std::make_shared<std::optional<Temperature>>();
  ForecastTemperatureFetcher fetcher;
  const auto opened_with =
    CommonInterface::GetComputerSettings().forecast_temperature;
  fetcher.Start([forecast, opened_with](Temperature value){
    auto &settings = CommonInterface::SetComputerSettings();
    if (fabs(settings.forecast_temperature.ToKelvin() -
             opened_with.ToKelvin()) > 0.01)
      return;

    settings.forecast_temperature = value;
    *forecast = value;
  });

  page.AddStepper(_("Max. temp."),
                  [forecast](LiteRow &row){
                    const auto t =
                      CommonInterface::GetComputerSettings()
                      .forecast_temperature;
                    row.value.Format("%.0f %s", t.ToUser(),
                                     Units::GetTemperatureName());
                    if (forecast->has_value() &&
                        fabs((*forecast)->ToKelvin() - t.ToKelvin()) < 0.01) {
                      row.value.Format("%.1f %s", t.ToUser(),
                                       Units::GetTemperatureName());
                      /* the source, right of the label */
                      row.detail = "DWD MOSMIX";
                    }
                  },
                  []{ SetMaxTemperatureByHand(-1); },
                  []{ SetMaxTemperatureByHand(1); });

  AddLiteMacCreadyRows(page);

  /* follow the ballast dump and the values a device sends */
  page.SetTimer([]{
    if (CommonInterface::GetComputerSettings().polar.ballast_timer_active)
      /* the dump updates the polar on the process timer; push it to
         the devices, like the flight setup dialogue */
      ActionInterface::SetBallastLitres(GetGlidePolar().GetBallastLitres());
  });

  page.Run();
}

/**
 * The alternates of the task manager, as a page opened them: the rows
 * keep this order, and #Update() refreshes their glide solutions.
 */
struct LiteFieldList {
  AlternateList alternates;

  LiteFieldList() noexcept {
    ProtectedTaskManager::Lease lease(*backend_components
                                      ->protected_task_manager);
    alternates = lease->GetAlternates();
  }

  void Update() noexcept {
    ProtectedTaskManager::Lease lease(*backend_components
                                      ->protected_task_manager);
    const AlternateList &latest = lease->GetAlternates();
    for (auto &a : alternates)
      for (const auto &fresh : latest)
        if (fresh.waypoint->id == a.waypoint->id) {
          a.solution = fresh.solution;
          break;
        }
  }
};

struct LiteFieldArrival {
  double height;
  bool reachable;
};

[[gnu::pure]]
static LiteFieldArrival
GetLiteFieldArrival(const AlternatePoint &field) noexcept
{
  const auto reach = GetWaypointReach(*field.waypoint);
  const double height = GetAlternateArrivalHeight(field.solution, reach);
  const bool reachable = reach.reachability != WaypointReachability::INVALID
    ? reach.IsReachable()
    : field.solution.IsOk() && height >= 0;
  return {height, reachable};
}

/**
 * The pin on a green square, or a cross on an amber one: the shape
 * says it as well as the colour.
 */
static void
SetLiteFieldIcon(LiteRow &row, bool reachable) noexcept
{
  row.icon = reachable ? LiteIcon::LANDABLE : LiteIcon::CROSS;
  row.icon_color = COLOR_WHITE;
  row.icon_background = reachable
    ? Color(0x16, 0xa3, 0x4a)
    : Color(0xb4, 0x53, 0x09);
}

/**
 * "Airfield" or "Field", how hard it is, and the runway length where it is known.
 */
static void
FormatLiteFieldType(StaticString<64> &buffer,
                    const Waypoint &waypoint) noexcept
{
  buffer = waypoint.IsAirport()
    ? C_("Lite menu", "Airfield")
    : C_("Lite menu", "Field");

  const auto difficulty = GetFieldDifficulty(waypoint);
  if (difficulty != FieldDifficulty::NONE) {
    buffer.append(" \xc2\xb7 ");
    buffer.append(difficulty == FieldDifficulty::VERY_DIFFICULT
                  ? _("very difficult") : _("difficult"));
  }

  if (waypoint.runway.IsLengthDefined()) {
    char length[32];
    FormatSmallUserDistance(length, waypoint.runway.GetLength());
    buffer.append(" \xc2\xb7 ");
    buffer.append(length);
  }
}

/**
 * The same for the rows of a list: the difficulty matters more than
 * the rest, and there is no room for both.
 */
static void
FormatLiteFieldRowType(StaticString<64> &buffer,
                       const Waypoint &waypoint) noexcept
{
  switch (GetFieldDifficulty(waypoint)) {
  case FieldDifficulty::NONE:
    FormatLiteFieldType(buffer, waypoint);
    break;

  case FieldDifficulty::DIFFICULT:
    buffer = _("difficult");
    break;

  case FieldDifficulty::VERY_DIFFICULT:
    buffer = _("very difficult");
    break;
  }
}

/**
 * Fly straight to @p waypoint, like the waypoint list's "Go to".
 */
static void
LiteGoto(WaypointPtr waypoint) noexcept
{
  if (data_components != nullptr &&
      data_components->waypoints != nullptr) {
    ScopeSuspendAllThreads suspend;
    data_components->waypoints->EraseTempGoto();
  }

  backend_components->protected_task_manager->DoGoto(std::move(waypoint));
}

/**
 * The sheet of one field: reachable or not, distance, arrival,
 * required glide ratio and bearing, then the actions.
 *
 * @return true if the pilot chose an action that leaves for the map
 */
static bool
ShowLiteFieldPage(LiteFieldList &fields, unsigned index) noexcept
{
  const AlternatePoint &field = fields.alternates[index];
  StaticString<64> title;
  title.SetUTF8(field.waypoint->name.c_str());
  LitePage page(title);

  page.AddInfo([&field](LiteRow &row){
    const auto arrival = GetLiteFieldArrival(field);
    row.title = arrival.reachable
      ? C_("Lite menu", "Reachable")
      : C_("Lite menu", "Out of reach");
    FormatLiteFieldType(row.detail, *field.waypoint);
    SetLiteFieldIcon(row, arrival.reachable);
  });

  page.AddInfoPair([&field](LiteRow &row){
    row.title = _("Distance");
    FormatUserDistanceSmart(field.solution.vector.distance,
                            row.value.buffer());
  }, [&field](LiteRow &row){
    row.title = _("Arrival");
    FormatRelativeUserAltitude(GetLiteFieldArrival(field).height,
                               row.value.buffer());
  });

  page.AddInfoPair([&field](LiteRow &row){
    row.title = _("Required glide ratio");
    const auto &solution = field.solution;
    const double height = solution.start_altitude -
      solution.min_arrival_altitude;
    if (solution.IsOk() && height > 0)
      row.value.Format("%.0f", solution.vector.distance / height);
    else
      row.value = "\xe2\x80\x94";
  }, [&field](LiteRow &row){
    row.title = _("Bearing");
    FormatBearing(row.value.buffer(), row.value.capacity(),
                  field.solution.vector.bearing);
  });

  page.SetTimer([&fields]{ fields.Update(); });

  using Style = LiteTileRenderer::Style;
  const WaypointPtr waypoint = field.waypoint;

  page.AddAction(C_("Lite menu", "Go here"), LiteIcon::GO, Style::PRIMARY,
                 [&page, waypoint]{
                   LiteGoto(waypoint);
                   page.SetModalResult(mrOK);
                 });

  page.AddAction(C_("Lite menu", "Show on the map"), LiteIcon::NONE,
                 Style::SOFT, [&page, waypoint]{
                   page.SetModalResult(mrOK);
                   PanTo(waypoint->location);
                 });

  page.AddAction(C_("Lite menu", "Frequency and information"),
                 LiteIcon::NONE, Style::SOFT, [waypoint]{
                   dlgWaypointDetailsShowModal(data_components
                                               ->waypoints.get(),
                                               waypoint, true, false);
                 });

  return page.Run() == mrOK;
}

void
ShowLiteLandablesPage() noexcept
{
  if (!backend_components->protected_task_manager)
    return;

  LiteFieldList fields;
  if (fields.alternates.empty()) {
    Message::AddMessage(_("No alternates available"));
    return;
  }

  LitePage page(C_("Lite menu", "Nearby fields"));

  /* "All" or only the fields within reach, like the prototype */
  auto reachable_only = std::make_shared<bool>(false);
  page.AddSegmented(_("All"), C_("Lite menu", "Within reach"),
                    [reachable_only]{ return *reachable_only; },
                    [reachable_only](bool second){
                      *reachable_only = second;
                    });

  for (unsigned i = 0; i < fields.alternates.size(); ++i) {
    page.AddLink([&fields, i](LiteRow &row){
      const AlternatePoint &field = fields.alternates[i];
      const auto arrival = GetLiteFieldArrival(field);
      row.title.SetUTF8(field.waypoint->name.c_str());

      StaticString<64> type;
      FormatLiteFieldRowType(type, *field.waypoint);
      row.detail.Format("%s \xc2\xb7 %s",
                        FormatUserDistanceSmart(field.solution.vector
                                                .distance).c_str(),
                        type.c_str());
      UseLanguageDecimalSeparator(row.detail.buffer());
      FormatRelativeUserAltitude(arrival.height, row.right.buffer());
      SetLiteFieldIcon(row, arrival.reachable);
      row.trailing = LiteRow::Trailing::CHEVRON;
    }, [&page, &fields, i]{
      if (ShowLiteFieldPage(fields, i))
        page.SetModalResult(mrOK);
    }, [&fields, i, reachable_only]{
      return !*reachable_only ||
        GetLiteFieldArrival(fields.alternates[i]).reachable;
    });
  }

  /* say so instead of showing an empty page */
  page.AddInfo([](LiteRow &row){
    row.title = C_("Lite menu", "No field within reach");
    SetLiteFieldIcon(row, false);
  }, [&fields, reachable_only]{
    return *reachable_only &&
      std::none_of(fields.alternates.begin(), fields.alternates.end(),
                   [](const AlternatePoint &field){
                     return GetLiteFieldArrival(field).reachable;
                   });
  });

  page.SetTimer([&fields]{ fields.Update(); });
  page.Run();
}

/* the "Task" pages */

/** the colours of the menu's task tile */
static constexpr Color TASK_ICON_COLOR = Color(0x6d, 0x28, 0xd9);
static constexpr Color TASK_ICON_BACKGROUND = Color(0xed, 0xe9, 0xfe);

/** the page closes to be built again, e.g. after a point was added */
static constexpr int mrRebuild = 100;

namespace {

/**
 * The task the task pages show and edit: a copy of the active task.
 * "Save" makes it the active task again, like closing the task
 * manager.
 */
struct LiteTaskEditor {
  std::unique_ptr<OrderedTask> task;

  /** changed since it was copied from the active task */
  bool modified = false;

  LiteTaskEditor() noexcept {
    Revert();
  }

  /** start again from the active task */
  void Revert() noexcept {
    task = backend_components->protected_task_manager->TaskClone();
    modified = false;
  }

  /** a point was added, moved, removed or changed */
  void Changed() noexcept {
    modified = true;
    task->ClearName();
    /* the last point is the finish, like on the map (after the scan
       that finds the finish, as "Make Finish" in the task manager) */
    task->UpdateStatsGeometry();
    task->GetFactory().CheckAddFinish();
    task->UpdateGeometry();
  }

  /**
   * Check the task, then make it the active task and save it as the
   * default task.
   *
   * @return false if the task is not valid (the pilot has been told
   * why) or could not be saved
   */
  bool Commit() noexcept;
};

} // anonymous namespace

bool
LiteTaskEditor::Commit() noexcept
{
  if (task->GetFactory().CheckAddFinish())
    modified = true;
  task->UpdateStatsGeometry();

  if (const auto errors = task->CheckTask();
      task->TaskSize() > 0 && IsError(errors)) {
    ShowMessageBox(getTaskValidationErrors(errors),
                   _("Validation Errors"), MB_OK | MB_ICONEXCLAMATION);
    return false;
  }

  try {
    CommitOrderedTask(*task);
  } catch (...) {
    ShowError(std::current_exception(), _("Failed to save file."));
    return false;
  }

  modified = false;
  return true;
}

/**
 * A question on a page of its own instead of a message box: the
 * question in a card, then one button per answer; the back button
 * and Escape cancel.
 *
 * @param secondary the second answer, or nullptr
 * @return 1 for @p primary, 2 for @p secondary, 0 to cancel
 */
static int
AskLiteQuestion(const char *title, const char *question,
                const char *detail, const char *primary,
                const char *secondary=nullptr) noexcept
{
  LitePage page(title);
  int answer = 0;

  page.AddInfo([question, detail](LiteRow &row){
    row.title = question;
    if (detail != nullptr)
      row.detail = detail;
  });

  page.AddAction(primary, LiteIcon::NONE, LiteTileRenderer::Style::PRIMARY,
                 [&page, &answer]{
                   answer = 1;
                   page.SetModalResult(mrOK);
                 });

  if (secondary != nullptr)
    page.AddAction(secondary, LiteIcon::NONE, LiteTileRenderer::Style::SOFT,
                   [&page, &answer]{
                     answer = 2;
                     page.SetModalResult(mrOK);
                   });

  /* the first answer has the focus for the hardware keys */
  page.SetInitialFocus(1);
  page.Run();
  return answer;
}

/**
 * A distance for a row, as round as the prototype's: "500 m",
 * "1.5 km", "32 km"; with the decimal separator of the language.
 */
static void
FormatLiteDistance(StaticString<64> &dest, double distance) noexcept
{
  const double user = Units::ToUserDistance(distance);
  if (user < 0.95)
    /* the smaller unit: metres, feet */
    dest = FormatUserDistanceSmart(distance, true, 999).c_str();
  else {
    const bool whole = user >= 10 || std::fabs(user - std::round(user)) < 0.05;
    dest = FormatUserDistance(distance, true, whole ? 0 : 1).c_str();
  }

  UseLanguageDecimalSeparator(dest.buffer());
}

[[gnu::pure]]
static const char *
GetTaskPointRole(const OrderedTaskPoint &tp) noexcept
{
  switch (tp.GetType()) {
  case TaskPointType::START:
    return C_("Lite task", "Start");

  case TaskPointType::FINISH:
    return C_("Lite task", "Finish");

  case TaskPointType::AAT:
    return C_("Lite task", "Area");

  default:
    return C_("Lite task", "Turn point");
  }
}

/**
 * The size of a zone the pilot may change: the radius of a cylinder
 * or of a sector, the width of a line.
 */
[[gnu::pure]]
static bool
IsZoneSizeEditable(const OrderedTask &task,
                   const ObservationZonePoint &oz) noexcept
{
  switch (oz.GetShape()) {
  case ObservationZone::Shape::SECTOR:
  case ObservationZone::Shape::ANNULAR_SECTOR:
  case ObservationZone::Shape::SYMMETRIC_SECTOR:
  case ObservationZone::Shape::CUSTOM_KEYHOLE:
    return true;

  case ObservationZone::Shape::LINE:
  case ObservationZone::Shape::CYLINDER:
    /* fixed by the FAI rules, like in the task point dialog */
    return task.GetFactoryType() != TaskFactoryType::FAI_GENERAL;

  default:
    return false;
  }
}

/**
 * The zone of a task point in words, e.g. "cylinder 500 m".
 */
static void
FormatZone(StaticString<64> &dest, const ObservationZonePoint &oz) noexcept
{
  StaticString<64> size;

  switch (oz.GetShape()) {
  case ObservationZone::Shape::LINE:
    FormatLiteDistance(size, ((const LineSectorZone &)oz).GetLength());
    dest.Format(C_("Lite task", "line %s"), size.c_str());
    return;

  case ObservationZone::Shape::CYLINDER:
  case ObservationZone::Shape::MAT_CYLINDER:
    FormatLiteDistance(size, ((const CylinderZone &)oz).GetRadius());
    dest.Format(C_("Lite task", "cylinder %s"), size.c_str());
    return;

  case ObservationZone::Shape::SECTOR:
  case ObservationZone::Shape::ANNULAR_SECTOR:
  case ObservationZone::Shape::SYMMETRIC_SECTOR:
    FormatLiteDistance(size, ((const SectorZone &)oz).GetRadius());
    dest.Format(C_("Lite task", "sector %s"), size.c_str());
    return;

  case ObservationZone::Shape::CUSTOM_KEYHOLE:
  case ObservationZone::Shape::DAEC_KEYHOLE:
    FormatLiteDistance(size, ((const KeyholeZone &)oz).GetRadius());
    dest.Format(C_("Lite task", "keyhole %s"), size.c_str());
    return;

  case ObservationZone::Shape::FAI_SECTOR:
    dest = C_("Lite task", "FAI sector");
    return;

  case ObservationZone::Shape::BGAFIXEDCOURSE:
  case ObservationZone::Shape::BGAENHANCEDOPTION:
  case ObservationZone::Shape::BGA_START:
    dest = C_("Lite task", "BGA sector");
    return;
  }

  dest.clear();
}

/**
 * "2. Sallanches"; with @p role, "1. Annecy (start)" and
 * "3. Annecy (finish)", like the prototype's list.
 */
static void
FormatTaskPointTitle(StaticString<64> &dest, const OrderedTask &task,
                     unsigned i, bool role) noexcept
{
  const OrderedTaskPoint &tp = task.GetTaskPoint(i);
  const char *name = tp.GetWaypoint().name.c_str();

  if (role && tp.GetType() == TaskPointType::START)
    dest.Format(C_("Lite task", "%u. %s (start)"), i + 1, name);
  else if (role && tp.GetType() == TaskPointType::FINISH)
    dest.Format(C_("Lite task", "%u. %s (finish)"), i + 1, name);
  else
    dest.Format("%u. %s", i + 1, name);
}

/**
 * The role and the zone of a task point, e.g.
 * "Turn point · cylinder 500 m".
 */
static void
FormatTaskPointDetail(StaticString<64> &dest, const OrderedTask &task,
                      unsigned i) noexcept
{
  const OrderedTaskPoint &tp = task.GetTaskPoint(i);
  StaticString<64> zone;
  FormatZone(zone, tp.GetObservationZone());
  if (zone.empty())
    dest = GetTaskPointRole(tp);
  else
    dest.Format("%s · %s", GetTaskPointRole(tp), zone.c_str());
}

/**
 * A row of the task as the prototype lists it: "1. Annecy (start)"
 * with its zone, then each turn point with the length of its leg.
 */
static void
FormatTaskSummaryRow(LiteRow &row, const OrderedTask &task,
                     unsigned i) noexcept
{
  FormatTaskPointTitle(row.title, task, i, true);
  if (i == 0) {
    /* the title says "start" already: "Line 1 km" */
    FormatZone(row.detail, task.GetTaskPoint(i).GetObservationZone());
    if (char &first = row.detail.buffer()[0]; first >= 'a' && first <= 'z')
      first -= 'a' - 'A';
  } else
    FormatLiteDistance(row.detail,
                       task.GetTaskPoint(i).GetNominalLegVector().distance);
}

/**
 * "Current task · 64 km"
 */
static void
FormatTaskHeader(StaticString<64> &dest, const char *label,
                 const OrderedTask &task) noexcept
{
  if (task.TaskSize() < 2) {
    dest = label;
    return;
  }

  StaticString<64> distance;
  FormatLiteDistance(distance, task.GetStats().distance_nominal);
  dest.Format("%s · %s", label, distance.c_str());
}

/**
 * The radius of a zone or the width of a line, by half a kilometre,
 * or by a tenth below half a kilometre (in the user's unit).
 */
static void
StepZoneSize(ObservationZonePoint &oz, int direction) noexcept
{
  auto &cylinder = (CylinderZone &)oz;
  const bool line = oz.GetShape() == ObservationZone::Shape::LINE;
  const double size = line ? 2 * cylinder.GetRadius() : cylinder.GetRadius();

  double user = Units::ToUserDistance(size);
  const bool fine = direction > 0 ? user < 0.49 : user < 0.51;
  user += direction * (fine ? 0.1 : 0.5);
  /* the limits of the task point dialog */
  user = std::clamp(user, 0.1, 200.);

  const double new_size = Units::ToSysDistance(user);
  cylinder.SetRadius(line ? new_size / 2 : new_size);
}

/**
 * May the pilot choose another shape for the zone of this point?
 */
[[gnu::pure]]
static bool
HasZoneChoice(const OrderedTask &task, unsigned index) noexcept
{
  const LegalPointSet valid = task.GetFactory().GetValidTypes(index);
  unsigned n = 0;
  for (unsigned i = 0; i < LegalPointSet::N; ++i)
    if (valid.Contains(TaskPointFactoryType(i)))
      ++n;
  return n > 1;
}

/**
 * Choose the shape of a task point's zone, among those the rules of
 * the task allow.
 *
 * @return true if the task was changed
 */
static bool
ShowLiteZoneTypePage(OrderedTask &task, unsigned index) noexcept
{
  AbstractTaskFactory &factory = task.GetFactory();
  const LegalPointSet valid = factory.GetValidTypes(index);
  const TaskPointFactoryType current = factory.GetType(task.GetPoint(index));

  LitePage page(C_("Lite task", "Zone"));
  bool changed = false;

  for (unsigned i = 0; i < LegalPointSet::N; ++i) {
    const auto type = TaskPointFactoryType(i);
    if (!valid.Contains(type))
      continue;

    page.AddLink([type, current](LiteRow &row){
      row.title = gettext(OrderedTaskPointName(type));
      if (type == current)
        row.trailing = LiteRow::Trailing::CHECK;
    }, [&page, &task, &changed, index, type]{
      changed = SetTaskPointType(task, index, type);
      page.SetModalResult(mrOK);
    });
  }

  page.Run();
  return changed;
}

/**
 * One point of the task being edited: its zone, its place in the
 * task, another waypoint, all its settings.
 */
static void
ShowLiteTaskPointPage(LiteTaskEditor &editor, unsigned index) noexcept
{
  std::optional<unsigned> focus;

  while (index < editor.task->TaskSize()) {
    OrderedTask &task = *editor.task;

    StaticString<64> title;
    FormatTaskPointTitle(title, task, index, false);
    LitePage page(title);

    /* the type of the point, e.g. "Turn point cylinder" */
    const bool zone_choice = HasZoneChoice(task, index);
    auto zone_row = [&task, index, zone_choice](LiteRow &row){
      row.title = C_("Lite task", "Zone");
      if (index >= task.TaskSize())
        return;

      const auto type = task.GetFactory().GetType(task.GetPoint(index));
      row.detail = gettext(OrderedTaskPointName(type));
      if (zone_choice)
        row.trailing = LiteRow::Trailing::CHEVRON;
    };

    if (zone_choice)
      page.AddLink(zone_row, [&page, &editor, index]{
        if (ShowLiteZoneTypePage(*editor.task, index)) {
          editor.Changed();
          /* another zone may have another size row */
          page.SetModalResult(mrRebuild);
        }
      });
    else
      page.AddInfo(zone_row);

    page.AddStepper(_("Radius"),
                    [&task, index](LiteRow &row){
                      if (index >= task.TaskSize())
                        return;

                      const auto &oz =
                        task.GetTaskPoint(index).GetObservationZone();
                      const double radius =
                        ((const CylinderZone &)oz).GetRadius();
                      const bool line =
                        oz.GetShape() == ObservationZone::Shape::LINE;
                      row.title = line ? _("Gate width") : _("Radius");
                      FormatUserDistance(line ? 2 * radius : radius,
                                         row.value.buffer(), true, 1);
                    },
                    [&editor, index]{
                      StepZoneSize(editor.task->GetPoint(index)
                                   .GetObservationZone(), -1);
                      editor.Changed();
                    },
                    [&editor, index]{
                      StepZoneSize(editor.task->GetPoint(index)
                                   .GetObservationZone(), 1);
                      editor.Changed();
                    },
                    [&task, index]{
                      return index < task.TaskSize() &&
                        IsZoneSizeEditable(task,
                                                task.GetTaskPoint(index)
                                                .GetObservationZone());
                    });

    const unsigned move_up_row = page.GetRowCount();
    page.AddAction(C_("Lite task", "Move up"), LiteIcon::CHEVRON_UP,
                   LiteTileRenderer::Style::SOFT,
                   [&page, &editor, &index, &focus, move_up_row]{
                     if (!editor.task->GetFactory().Swap(index - 1, true))
                       return;
                     --index;
                     editor.Changed();
                     /* at the top, "Move up" is greyed out */
                     focus = index > 0 ? move_up_row : move_up_row + 1;
                     page.SetModalResult(mrRebuild);
                   },
                   [index]{ return index > 0; });

    const unsigned move_down_row = page.GetRowCount();
    page.AddAction(C_("Lite task", "Move down"), LiteIcon::CHEVRON_DOWN,
                   LiteTileRenderer::Style::SOFT,
                   [&page, &editor, &index, &focus, move_down_row]{
                     if (!editor.task->GetFactory().Swap(index, true))
                       return;
                     ++index;
                     editor.Changed();
                     focus = index + 1 < editor.task->TaskSize()
                       ? move_down_row
                       : move_down_row - 1;
                     page.SetModalResult(mrRebuild);
                   },
                   [&task, index]{ return index + 1 < task.TaskSize(); });

    page.AddAction(C_("Lite task", "Another waypoint"), LiteIcon::LANDABLE,
                   LiteTileRenderer::Style::SOFT,
                   [&page, &editor, index]{
                     OrderedTask &t = *editor.task;
                     const GeoPoint &around = index > 0
                       ? t.GetPoint(index - 1).GetLocation()
                       : CommonInterface::Basic().location;
                     auto wp = ShowLiteWaypointPicker(around);
                     if (wp == nullptr)
                       return;

                     t.GetFactory().Relocate(index, std::move(wp));
                     editor.Changed();
                     /* the title has the name */
                     page.SetModalResult(mrRebuild);
                   });

    page.AddAction(_("Details"), LiteIcon::INFO,
                   LiteTileRenderer::Style::SOFT,
                   [&task, index]{
                     dlgWaypointDetailsShowModal(data_components
                                                 ->waypoints.get(),
                                                 task.GetPoint(index)
                                                 .GetWaypointPtr(),
                                                 false);
                   });

    page.AddAction(C_("Lite task", "All settings of the point"),
                   LiteIcon::GEAR, LiteTileRenderer::Style::SOFT,
                   [&page, &editor, index]{
                     /* angles, alternate starts, score exit */
                     if (dlgTaskPointShowModal(*editor.task, index))
                       editor.Changed();
                     page.SetModalResult(mrRebuild);
                   });

    page.AddAction(C_("Lite task", "Remove this point"), LiteIcon::NONE,
                   LiteTileRenderer::Style::SOFT,
                   [&page, &editor, index]{
                     if (!editor.task->GetFactory().Remove(index))
                       return;
                     editor.Changed();
                     page.SetModalResult(mrOK);
                   });

    if (focus)
      page.SetInitialFocus(*focus);

    if (page.Run() != mrRebuild)
      return;
  }
}

/**
 * Add a waypoint at the end of the task, before the finish if there
 * is one.
 */
static bool
AppendTaskPoint(OrderedTask &task) noexcept
{
  const unsigned n = task.TaskSize();
  const GeoPoint &around = n > 0
    ? task.GetPoint(n - 1).GetLocation()
    : CommonInterface::Basic().location;
  auto wp = ShowLiteWaypointPicker(around);
  if (wp == nullptr)
    return false;

  AbstractTaskFactory &factory = task.GetFactory();
  std::unique_ptr<OrderedTaskPoint> point;
  if (n == 0)
    point = factory.CreateStart(std::move(wp));
  else
    point = factory.CreateIntermediate(std::move(wp));
  return point != nullptr && factory.Append(*point, true);
}

/**
 * The prototype's "Edit the task": the points, each with a button to
 * remove it, "Add a point" and "Save".
 */
static void
ShowLiteTaskEditPage(LiteTaskEditor &editor) noexcept
{
  std::optional<unsigned> focus;

  while (true) {
    OrderedTask &task = *editor.task;
    LitePage page(C_("Lite task", "Edit the task"));

    const unsigned first_point_row = page.GetRowCount();
    for (unsigned i = 0; i < task.TaskSize(); ++i)
      page.AddLink([&editor, i](LiteRow &row){
        if (i >= editor.task->TaskSize())
          return;

        FormatTaskPointTitle(row.title, *editor.task, i, false);
        FormatTaskPointDetail(row.detail, *editor.task, i);
      }, [&page, &editor, &focus, i, first_point_row]{
        ShowLiteTaskPointPage(editor, i);
        focus = first_point_row + std::min(i, editor.task->TaskSize());
        page.SetModalResult(mrRebuild);
      }, LiteIcon::CROSS, [&page, &editor, &focus, i, first_point_row]{
        if (!editor.task->GetFactory().Remove(i))
          return;
        editor.Changed();
        /* the focus stays where it was, on the next point */
        const unsigned n = editor.task->TaskSize();
        focus = first_point_row + (i < n ? i : n);
        page.SetModalResult(mrRebuild);
      });

    if (task.TaskSize() == 0)
      page.AddInfo([](LiteRow &row){
        row.title = C_("Lite task", "No points yet");
        row.detail = C_("Lite task", "Add the start, the turn points, "
                        "then the finish");
      });

    const unsigned add_row = page.GetRowCount();
    page.AddAction(C_("Lite task", "Add a point"), LiteIcon::PLUS,
                   LiteTileRenderer::Style::SOFT,
                   [&page, &editor, &focus, add_row]{
                     if (!AppendTaskPoint(*editor.task))
                       return;
                     editor.Changed();
                     /* the button moves down by one row */
                     focus = add_row + 1;
                     page.SetModalResult(mrRebuild);
                   },
                   [&editor]{ return !editor.task->IsFull(); });

    page.AddAction(C_("Lite task", "Reverse the task"), LiteIcon::NONE,
                   LiteTileRenderer::Style::SOFT,
                   [&page, &editor]{
                     ReverseOrderedTask(*editor.task);
                     editor.Changed();
                     page.SetModalResult(mrRebuild);
                   },
                   nullptr,
                   [&editor]{ return editor.task->TaskSize() >= 2; });

    page.AddAction(_("Clear All"), LiteIcon::NONE,
                   LiteTileRenderer::Style::SOFT,
                   [&page, &editor]{
                     if (editor.task->TaskSize() >= 2 &&
                         AskLiteQuestion(C_("Lite task", "Edit the task"),
                                         _("Clear all points?"), nullptr,
                                         _("Clear All")) != 1)
                       return;

                     editor.task->RemoveAllPoints();
                     editor.Changed();
                     page.SetModalResult(mrRebuild);
                   },
                   nullptr,
                   [&editor]{ return editor.task->TaskSize() > 0; });

    page.AddAction(_("Save"), LiteIcon::CHECK,
                   LiteTileRenderer::Style::PRIMARY,
                   [&page, &editor]{
                     if (editor.Commit())
                       page.SetModalResult(mrOK);
                   });

    if (focus)
      page.SetInitialFocus(*focus);
    focus.reset();

    switch (page.Run()) {
    case mrRebuild:
      continue;

    case mrOK:
      return;

    default:
      /* back, or Escape */
      if (!editor.modified)
        return;

      switch (AskLiteQuestion(C_("Lite task", "Edit the task"),
                              C_("Lite task",
                                 "Save the changes to the task?"),
                              C_("Lite task", "The task has been modified"),
                              _("Save"),
                              C_("Lite task", "Discard the changes"))) {
      case 1:
        if (editor.Commit())
          return;
        break;

      case 2:
        editor.Revert();
        return;
      }
    }
  }
}

/**
 * Save the task in a file of its own, under a name the pilot types,
 * like the task manager's "Save".
 *
 * @return true if the task was saved
 */
static bool
SaveTaskAs(LiteTaskEditor &editor) noexcept
{
  OrderedTask &task = *editor.task;
  AbstractTaskFactory &factory = task.GetFactory();
  factory.UpdateStatsGeometry();
  if (factory.CheckAddFinish())
    factory.UpdateGeometry();

  if (const auto errors = task.CheckTask(); IsError(errors)) {
    ShowMessageBox(getTaskValidationErrors(errors), _("Task not saved"),
                   MB_ICONEXCLAMATION);
    return false;
  }

  StaticString<64> name;
  name.clear();
  if (!LiteTextEntry(name, _("Enter a task name")) || name.empty())
    return false;

  OrderedTaskSave(task, name);

  /* the active task takes the new name */
  editor.modified = true;
  editor.Commit();
  DirtyTaskListPanel();
  return true;
}

/**
 * The file name of a saved task without ".tsk".
 */
static void
FormatSavedTaskName(StaticString<64> &dest, const char *name) noexcept
{
  dest = name;
  const std::string_view view{dest.c_str()};
  if (view.size() > 4 &&
      StringIsEqualIgnoreCase(view.data() + view.size() - 4, ".tsk"))
    dest.Truncate(view.size() - 4);
}

[[gnu::pure]]
static bool
IsCupFile(Path path) noexcept
{
  return StringEndsWithIgnoreCase(path.c_str(), ".cup");
}

[[gnu::pure]]
static bool
IsXCSoarTaskFile(Path path) noexcept
{
  return StringEndsWithIgnoreCase(path.c_str(), ".tsk");
}

[[gnu::pure]]
static bool
IsDefaultTaskFile(Path path) noexcept
{
  return StringIsEqualIgnoreCase(path.GetBase().c_str(), "Default.tsk");
}

enum class SavedTaskResult : uint8_t {
  NONE,
  /** renamed or deleted: scan the files again */
  LIST_CHANGED,
  /** it is the active task now */
  LOADED,
};

/**
 * A saved task: its points, "Use this task", "Rename", "Delete".
 */
static SavedTaskResult
ShowLiteSavedTaskPage(LiteTaskEditor &editor, TaskStore &store,
                      unsigned index) noexcept
{
  StaticString<64> title;
  FormatSavedTaskName(title, store.GetName(index));
  LitePage page(title);

  const OrderedTask *task =
    store.GetTask(index, CommonInterface::GetComputerSettings().task,
                  data_components->waypoints.get());

  if (task == nullptr)
    page.AddInfo([](LiteRow &row){
      row.title = C_("Lite task", "This task cannot be read");
      row.detail = C_("Lite task", "Its waypoints may be missing");
    });
  else {
    page.AddHeader([task](StaticString<64> &dest){
      FormatTaskHeader(dest, OrderedTaskFactoryName(task->GetFactoryType()),
                       *task);
    });

    for (unsigned i = 0; i < task->TaskSize(); ++i)
      page.AddInfo([task, i](LiteRow &row){
        FormatTaskSummaryRow(row, *task, i);
      });
  }

  SavedTaskResult result = SavedTaskResult::NONE;
  const Path path = store.GetPath(index);
  const bool cup = IsCupFile(path);

  page.AddAction(C_("Lite task", "Use this task"), LiteIcon::GO,
                 LiteTileRenderer::Style::PRIMARY,
                 [&]{
                   editor.task =
                     task->Clone(CommonInterface::GetComputerSettings().task);
                   editor.task->SetName(store.GetName(index));
                   editor.modified = true;
                   if (!editor.Commit())
                     /* not valid: let the pilot fix it */
                     ShowLiteTaskEditPage(editor);
                   result = SavedTaskResult::LOADED;
                   page.SetModalResult(mrOK);
                 },
                 [task]{ return task != nullptr; });

  page.AddAction(_("Rename"), LiteIcon::NONE, LiteTileRenderer::Style::SOFT,
                 [&]{
                   StaticString<64> old_name;
                   FormatSavedTaskName(old_name, store.GetName(index));
                   StaticString<40> name(old_name.c_str());
                   if (!LiteTextEntry(name, _("Enter a task name")) ||
                       name.empty())
                     return;

                   name.append(".tsk");
                   const auto tasks_path =
                     MakeLocalPath(GetFileTypeDefaultDir(FileType::TASK)
                                   .c_str());
                   File::Rename(path, AllocatedPath::Build(tasks_path, name));
                   result = SavedTaskResult::LIST_CHANGED;
                   page.SetModalResult(mrOK);
                 },
                 [cup]{ return !cup; });

  page.AddAction(C_("Button", "Delete"), LiteIcon::NONE,
                 LiteTileRenderer::Style::SOFT,
                 [&]{
                   if (AskLiteQuestion(title, _("Delete the selected task?"),
                                       store.GetName(index),
                                       C_("Button", "Delete")) != 1)
                     return;

                   File::Delete(path);
                   result = SavedTaskResult::LIST_CHANGED;
                   page.SetModalResult(mrOK);
                 },
                 [cup]{ return !cup; });

  page.Run();
  return result;
}

/**
 * Fly the task: back to it after "Go to" or an abort, then the map.
 */
static void
FollowTask() noexcept
{
  bool ordered;
  {
    ProtectedTaskManager::Lease task_manager{
      *backend_components->protected_task_manager};
    ordered = task_manager->GetMode() == TaskType::ORDERED;
  }

  if (!ordered)
    InputEvents::eventAbortTask("resume");
}

void
ShowLiteTaskPage() noexcept
{
  if (!backend_components->protected_task_manager)
    return;

  LiteTaskEditor editor;

  /* the files are scanned again after a change only */
  TaskStore store;
  store.Scan(true);

  /* the button that keeps the focus when the page is built again:
     the rows above it may have changed */
  enum class Focus : uint8_t {
    NONE, FOLLOW, EDIT, SAVE, SAVED_TASK, ADVANCED,
  } focus = Focus::NONE;
  unsigned focus_saved_task = 0;

  const auto focus_here = [&focus](LitePage &page, Focus which){
    if (focus == which)
      page.SetInitialFocus(page.GetRowCount());
  };

  while (true) {
    /* the rows read the task when they are drawn, through the
       editor: a page on top may replace or shorten it */
    const OrderedTask &task = *editor.task;
    LitePage page(_("Task"));

    page.AddHeader([&editor](StaticString<64> &dest){
      FormatTaskHeader(dest, C_("Lite task", "Current task"), *editor.task);
    });

    for (unsigned i = 0; i < task.TaskSize(); ++i)
      page.AddInfo([&editor, i](LiteRow &row){
        if (i < editor.task->TaskSize())
          FormatTaskSummaryRow(row, *editor.task, i);
      });

    if (task.TaskSize() == 0)
      page.AddInfo([](LiteRow &row){
        row.title = C_("Lite task", "No task");
        row.detail = C_("Lite task", "Make one, or use a saved task");
      });

    focus_here(page, Focus::FOLLOW);
    page.AddAction(C_("Lite task", "Fly this task"), LiteIcon::NONE,
                   LiteTileRenderer::Style::PRIMARY,
                   [&page]{
                     FollowTask();
                     page.SetModalResult(mrOK);
                   },
                   [&editor]{
                     const OrderedTask &t = *editor.task;
                     return t.TaskSize() >= 2 && !IsError(t.CheckTask());
                   });

    focus_here(page, Focus::EDIT);
    page.AddAction(task.TaskSize() > 0
                   ? C_("Lite task", "Edit the task")
                   : C_("Lite task", "Make a task"),
                   LiteIcon::NONE, LiteTileRenderer::Style::SOFT,
                   [&page, &editor, &focus]{
                     ShowLiteTaskEditPage(editor);
                     focus = Focus::EDIT;
                     page.SetModalResult(mrRebuild);
                   });

    page.AddHeader(C_("Lite task", "Saved tasks"));

    focus_here(page, Focus::SAVE);
    page.AddLink([&editor](LiteRow &row){
      row.title = C_("Lite task", "Save the current task");
      row.detail = C_("Lite task", "Under a name, to fly it again");
      row.icon = LiteIcon::PLUS;
      row.icon_color = TASK_ICON_COLOR;
      row.icon_background = TASK_ICON_BACKGROUND;
      row.disabled = editor.task->TaskSize() < 2;
    }, [&page, &editor, &store, &focus]{
      if (editor.task->TaskSize() < 2 || !SaveTaskAs(editor))
        return;
      store.Scan(true);
      focus = Focus::SAVE;
      page.SetModalResult(mrRebuild);
    });

    unsigned n_saved = 0;
    for (unsigned i = 0; i < store.Size(); ++i) {
      if (IsDefaultTaskFile(store.GetPath(i)))
        /* the current task, saved on every change */
        continue;

      ++n_saved;
      if (i == focus_saved_task)
        focus_here(page, Focus::SAVED_TASK);
      page.AddLink([&store, i](LiteRow &row){
        if (i >= store.Size())
          return;

        FormatSavedTaskName(row.title, store.GetName(i));

        const Path path = store.GetPath(i);
        if (IsXCSoarTaskFile(path)) {
          /* one small file each: read when the row is drawn */
          if (const OrderedTask *saved =
              store.GetTask(i, CommonInterface::GetComputerSettings().task,
                            data_components->waypoints.get()))
            FormatTaskHeader(row.detail,
                             OrderedTaskFactoryName(saved->GetFactoryType()),
                             *saved);
        } else if (IsCupFile(path))
          row.detail = C_("Lite task", "SeeYou file");
        else
          row.detail = C_("Lite task", "From a flight log");

        row.trailing = LiteRow::Trailing::CHEVRON;
        row.icon = LiteIcon::TASK;
        row.icon_color = TASK_ICON_COLOR;
        row.icon_background = TASK_ICON_BACKGROUND;
      }, [&page, &editor, &store, &focus, &focus_saved_task, i]{
        switch (ShowLiteSavedTaskPage(editor, store, i)) {
        case SavedTaskResult::NONE:
          return;

        case SavedTaskResult::LIST_CHANGED:
          store.Scan(true);
          focus = Focus::SAVED_TASK;
          focus_saved_task = i;
          break;

        case SavedTaskResult::LOADED:
          focus = Focus::FOLLOW;
          break;
        }

        page.SetModalResult(mrRebuild);
      });
    }

    if (n_saved == 0)
      page.AddInfo([](LiteRow &row){
        row.title = C_("Lite task", "No saved task");
      });

    page.AddHeader(C_("Lite task", "More"));

    page.AddLink([](LiteRow &row){
      row.title = C_("Lite task", "Declare to the logger");
      row.detail = C_("Lite task", "Sends the task to the connected "
                      "loggers");
      row.icon = LiteIcon::CHECK;
      row.icon_color = TASK_ICON_COLOR;
      row.icon_background = TASK_ICON_BACKGROUND;
      /* no real device in simulator mode */
      row.disabled = is_simulator();
    }, [&editor]{
      if (!is_simulator())
        DeclareOrderedTask(*editor.task);
    });

#ifdef HAVE_ZXING
    page.AddLink([&editor](LiteRow &row){
      row.title = _("Show QR Code");
      row.detail = C_("Lite task", "To share the task with another pilot");
      row.icon = LiteIcon::GRID;
      row.icon_color = TASK_ICON_COLOR;
      row.icon_background = TASK_ICON_BACKGROUND;
      row.disabled = editor.task->TaskSize() < 2;
    }, [&editor]{
      if (editor.task->TaskSize() >= 2)
        ShowTaskQRCode(*editor.task);
    });
#endif

    if (HaveQRScanner())
      page.AddLink([](LiteRow &row){
        row.title = _("Scan QR Code");
        row.detail = C_("Lite task", "The task of another pilot");
        row.icon = LiteIcon::GRID;
        row.icon_color = TASK_ICON_COLOR;
        row.icon_background = TASK_ICON_BACKGROUND;
      }, []{ ScanTaskQRCode(); });

    focus_here(page, Focus::ADVANCED);
    page.AddLink([](LiteRow &row){
      row.title = C_("Lite task", "Rules and advanced options");
      row.detail = C_("Lite task", "Task type, start and finish, AAT");
      row.trailing = LiteRow::Trailing::CHEVRON;
      row.icon = LiteIcon::GEAR;
      row.icon_color = Color(0x33, 0x41, 0x55);
      row.icon_background = TASK_ICON_BACKGROUND;
    }, [&page, &editor, &focus]{
      dlgTaskManagerShowModal();
      editor.Revert();
      focus = Focus::ADVANCED;
      page.SetModalResult(mrRebuild);
    });

    focus = Focus::NONE;

    if (page.Run() != mrRebuild)
      return;
  }
}

/**
 * The pin of the prototype's waypoint rows, blue on pale blue.
 */
static void
SetLiteWaypointIcon(LiteRow &row) noexcept
{
  row.icon = LiteIcon::LANDABLE;
  row.icon_color = Color(0x1d, 0x4e, 0xd8);
  row.icon_background = Color(0xdb, 0xea, 0xfe);
}

/**
 * The distance from @p location and the kind of waypoint.
 */
static void
FormatLiteWaypointDetail(StaticString<64> &buffer, const Waypoint &waypoint,
                         const GeoPoint &location) noexcept
{
  StaticString<64> type;
  if (waypoint.IsLandable())
    FormatLiteFieldRowType(type, waypoint);
  else
    type = GetWaypointTypeName(waypoint);

  if (location.IsValid()) {
    buffer.Format("%s \xc2\xb7 %s",
                  FormatUserDistanceSmart(location.Distance(waypoint
                                                            .location))
                  .c_str(),
                  type.c_str());
    UseLanguageDecimalSeparator(buffer.buffer());
  } else
    buffer = type;
}

/**
 * The waypoints whose name contains @p name, or those within 100 km
 * when @p name is empty, the nearest first; at most @p max of them.
 */
static void
FillLiteWaypointList(WaypointList &list, const Waypoints &waypoints,
                     const GeoPoint &location, const char *name,
                     std::size_t max) noexcept
{
  list.clear();

  WaypointFilter filter;
  filter.Clear();
  filter.name = name;
  if (filter.name.empty()) {
    if (!location.IsValid())
      return;
    filter.distance = 100000;
  }

  WaypointListBuilder builder(filter, location, list, nullptr, 0);
  builder.Visit(waypoints);
  if (location.IsValid())
    list.SortByDistance(location);
  else
    list.SortByName();
  list.MakeUnique();

  if (list.size() > max)
    list.erase(list.begin() + max, list.end());
}

WaypointPtr
ShowLiteWaypointPicker(const GeoPoint &location) noexcept
{
  if (data_components == nullptr || data_components->waypoints == nullptr)
    return nullptr;

  const Waypoints &waypoints = *data_components->waypoints;

  /* the page holds a fixed number of rows; a search fills them */
  constexpr std::size_t MAX_ROWS = 40;

  StaticString<WaypointFilter::NAME_LENGTH + 1> name;
  name.clear();

  WaypointList list;
  FillLiteWaypointList(list, waypoints, location, name, MAX_ROWS);

  WaypointPtr result;

  LitePage page(C_("Lite menu", "Waypoints"));

  page.AddLink([&name](LiteRow &row){
    if (name.empty()) {
      row.title = C_("Lite menu", "Search");
      row.detail = C_("Lite menu", "Name or code");
    } else {
      row.title = name;
      row.detail = C_("Lite menu", "Search");
    }
  }, [&]{
    /* like the waypoint list: only keys that still match a name */
    const auto allowed = [&waypoints](const char *input){
      static char buffer[256];
      return waypoints.SuggestNameSubstring(input, buffer,
                                            std::size(buffer));
    };

    if (LiteTextEntry(name, C_("Lite menu", "Search"), allowed))
      FillLiteWaypointList(list, waypoints, location, name, MAX_ROWS);
  });

  for (std::size_t i = 0; i < MAX_ROWS; ++i) {
    page.AddLink([&list, &location, i](LiteRow &row){
      if (i >= list.size())
        return;

      const Waypoint &waypoint = *list[i].waypoint;
      row.title.SetUTF8(waypoint.name.c_str());
      FormatLiteWaypointDetail(row.detail, waypoint, location);
      SetLiteWaypointIcon(row);
      row.trailing = LiteRow::Trailing::CHEVRON;
    }, [&page, &list, &result, i]{
      if (i >= list.size())
        return;

      result = list[i].waypoint;
      page.SetModalResult(mrOK);
    }, [&list, i]{
      return i < list.size();
    });
  }

  page.AddInfo([](LiteRow &row){
    row.title = C_("Lite menu", "No waypoint found");
  }, [&list]{
    return list.empty();
  });

  page.Run();
  return result;
}

/**
 * A point of the ordered task, as the task point page shows it.
 */
struct LiteTaskPoint {
  WaypointPtr waypoint;
  TaskPointType type;
};

/**
 * The points of the ordered task.
 *
 * @param active is set to the index of the active point, or past the
 * end while the task is not flown (go to, abort)
 */
static std::vector<LiteTaskPoint>
GetLiteTaskPoints(unsigned &active) noexcept
{
  std::vector<LiteTaskPoint> points;

  ProtectedTaskManager::Lease lease(*backend_components
                                    ->protected_task_manager);
  const OrderedTask &task = lease->GetOrderedTask();
  for (unsigned i = 0; i < task.TaskSize(); ++i) {
    const OrderedTaskPoint &point = task.GetPoint(i);
    points.push_back({point.GetWaypointPtr(), point.GetType()});
  }

  active = lease->GetMode() == TaskType::ORDERED
    ? task.GetActiveIndex()
    : points.size();
  return points;
}

[[gnu::const]]
static const char *
GetLiteTaskPointRole(TaskPointType type) noexcept
{
  switch (type) {
  case TaskPointType::START:
    return C_("Lite menu", "Start");

  case TaskPointType::FINISH:
    return C_("Lite menu", "Finish");

  case TaskPointType::AST:
  case TaskPointType::AAT:
  case TaskPointType::UNORDERED:
    break;
  }

  return C_("Lite menu", "Turnpoint");
}

/**
 * The points of the task; choosing one flies the task from there.
 *
 * @return true if the pilot chose a point
 */
static bool
ShowLiteTaskPointChoice() noexcept
{
  unsigned active;
  const auto points = GetLiteTaskPoints(active);
  if (points.empty())
    return false;

  const GeoPoint location = CommonInterface::Basic().location;

  LitePage page(C_("Lite menu", "Task point"));

  for (unsigned i = 0; i < points.size(); ++i) {
    page.AddLink([&points, &location, active, i](LiteRow &row){
      const auto &point = points[i];
      row.title.Format("%u. ", i + 1);
      row.title.append(point.waypoint->name.c_str());

      const char *role = GetLiteTaskPointRole(point.type);
      if (location.IsValid()) {
        row.detail.Format("%s \xc2\xb7 %s",
                          FormatUserDistanceSmart(location.Distance(
                            point.waypoint->location)).c_str(),
                          role);
        UseLanguageDecimalSeparator(row.detail.buffer());
      } else
        row.detail = role;

      row.icon = LiteIcon::TASK;
      row.icon_color = Color(0x6d, 0x28, 0xd9);
      row.icon_background = Color(0xed, 0xe9, 0xfe);
      row.trailing = i == active
        ? LiteRow::Trailing::CHECK
        : LiteRow::Trailing::CHEVRON;
    }, [&page, i]{
      {
        ProtectedTaskManager::ExclusiveLease lease(
          *backend_components->protected_task_manager);
        if (lease->GetMode() != TaskType::ORDERED)
          (void)lease->Resume();
        lease->SetActiveTaskPoint(i);
      }

      page.SetModalResult(mrOK);
    });
  }

  return page.Run() == mrOK;
}

void
ShowLiteGotoPage() noexcept
{
  if (!backend_components->protected_task_manager)
    return;

  LiteFieldList fields;

  LitePage page(C_("Lite menu", "Go to"));

  page.AddHeader(C_("Lite menu", "Fields within reach"));

  for (unsigned i = 0; i < fields.alternates.size(); ++i) {
    page.AddLink([&fields, i](LiteRow &row){
      const AlternatePoint &field = fields.alternates[i];
      const auto arrival = GetLiteFieldArrival(field);
      row.title.SetUTF8(field.waypoint->name.c_str());

      StaticString<64> type;
      FormatLiteFieldRowType(type, *field.waypoint);
      row.detail.Format("%s \xc2\xb7 %s",
                        FormatUserDistanceSmart(field.solution.vector
                                                .distance).c_str(),
                        type.c_str());
      UseLanguageDecimalSeparator(row.detail.buffer());
      FormatRelativeUserAltitude(arrival.height, row.right.buffer());
      SetLiteFieldIcon(row, arrival.reachable);
      row.trailing = LiteRow::Trailing::CHEVRON;
    }, [&page, &fields, i]{
      if (ShowLiteFieldPage(fields, i))
        page.SetModalResult(mrOK);
    }, [&fields, i]{
      return GetLiteFieldArrival(fields.alternates[i]).reachable;
    });
  }

  page.AddInfo([](LiteRow &row){
    row.title = C_("Lite menu", "No field within reach");
    SetLiteFieldIcon(row, false);
  }, [&fields]{
    return std::none_of(fields.alternates.begin(), fields.alternates.end(),
                        [](const AlternatePoint &field){
                          return GetLiteFieldArrival(field).reachable;
                        });
  });

  page.AddHeader(C_("Lite menu", "Other destinations"));

  page.AddLink([](LiteRow &row){
    row.title = C_("Lite menu", "Waypoints and turnpoints");
    row.detail = C_("Lite menu", "Search by name");
    SetLiteWaypointIcon(row);
    row.trailing = LiteRow::Trailing::CHEVRON;
  }, [&page]{
    auto waypoint =
      ShowLiteWaypointPicker(CommonInterface::Basic().location);
    if (waypoint != nullptr) {
      LiteGoto(std::move(waypoint));
      page.SetModalResult(mrOK);
    }
  });

  unsigned active;
  const auto points = GetLiteTaskPoints(active);
  if (!points.empty()) {
    page.AddLink([&points, active](LiteRow &row){
      row.title = C_("Lite menu", "Task point");
      if (active < points.size())
        row.detail.SetUTF8(points[active].waypoint->name.c_str());
      else
        row.detail = C_("Lite menu", "Resume the task");

      row.icon = LiteIcon::TASK;
      row.icon_color = Color(0x6d, 0x28, 0xd9);
      row.icon_background = Color(0xed, 0xe9, 0xfe);
      row.trailing = LiteRow::Trailing::CHEVRON;
    }, [&page]{
      if (ShowLiteTaskPointChoice())
        page.SetModalResult(mrOK);
    });
  }

  page.SetTimer([&fields]{ fields.Update(); });
  page.Run();
}

/* the colours of the icons of the "My flight", "Settings" and "Info"
   pages, from the prototype */
static constexpr Color FLIGHT_ICON_COLOR = Color(0x43, 0x38, 0xca);
static constexpr Color FLIGHT_ICON_BACKGROUND = Color(0xe0, 0xe7, 0xff);
static constexpr Color SETTINGS_ICON_COLOR = Color(0x33, 0x41, 0x55);
static constexpr Color SETTINGS_ICON_BACKGROUND = Color(0xd5, 0xf0, 0xee);

static void
SetLiteSettingsIcon(LiteRow &row, LiteIcon icon) noexcept
{
  row.icon = icon;
  row.icon_color = SETTINGS_ICON_COLOR;
  row.icon_background = SETTINGS_ICON_BACKGROUND;
}

/**
 * A row that opens a page: its title, an icon and a chevron.
 */
static LiteRowRenderer::Content
LiteLinkRow(const char *title, LiteIcon icon,
            std::function<void(LiteRow &)> detail=nullptr) noexcept
{
  return [title, icon, detail](LiteRow &row){
    row.title = title;
    if (detail)
      detail(row);
    SetLiteSettingsIcon(row, icon);
    row.trailing = LiteRow::Trailing::CHEVRON;
  };
}

static const FlightStatistics *
GetFlightStatistics() noexcept
{
  return backend_components != nullptr &&
    backend_components->glide_computer
    ? &backend_components->glide_computer->GetFlightStats()
    : nullptr;
}

/**
 * The curve of the altitude since the take-off, as the barogram
 * InfoBox draws it.
 */
static void
DrawLiteBarogram(Canvas &canvas, const PixelRect &rc,
                 const Font &label_font) noexcept
{
  canvas.Select(label_font);
  canvas.SetBackgroundTransparent();
  canvas.SetTextColor(HasColors() ? COLOR_TEXT_SECONDARY : COLOR_BLACK);
  canvas.DrawText(rc.GetTopLeft(), C_("Lite menu", "Barogram"));

  PixelRect chart_rc = rc;
  chart_rc.top += label_font.GetHeight() + Layout::GetTextPadding();

  const FlightStatistics *fs = GetFlightStatistics();
  bool empty = fs == nullptr;
  if (fs != nullptr) {
    const std::lock_guard lock{fs->mutex};
    empty = !fs->altitude.HasResult();
  }

  if (empty) {
    canvas.SetTextColor(HasColors() ? COLOR_TEXT_SECONDARY : COLOR_BLACK);
    const char *text = C_("Lite menu", "No data before the take-off");
    const PixelSize size = canvas.CalcTextSize(text);
    canvas.DrawText(chart_rc.CenteredTopLeft(size), text);
    return;
  }

  /* one curve of the altitude, from the lowest to the highest point,
     as in the prototype; the detailed analysis has the full chart */
  const std::lock_guard lock{fs->mutex};
  const auto slots = fs->altitude.GetSlots();
  if (slots.empty())
    return;

  const unsigned pen_width = Layout::ScalePenWidth(2);
  chart_rc.Grow(-int(pen_width));

  const double min_x = fs->altitude.GetMinX();
  const double range_x = std::max(fs->altitude.GetMaxX() - min_x, 1e-6);
  const double min_y = fs->altitude.GetMinY();
  const double range_y = std::max(fs->altitude.GetMaxY() - min_y, 1.);

  std::vector<BulkPixelPoint> points;
  points.reserve(slots.size());
  for (const auto &slot : slots)
    points.emplace_back(chart_rc.left +
                        int((slot.x - min_x) / range_x *
                            chart_rc.GetWidth()),
                        chart_rc.bottom -
                        int((slot.y - min_y) / range_y *
                            chart_rc.GetHeight()));

  const Color curve_color = HasColors() && !IsDithered()
    ? Color(0x3b, 0x82, 0xf6)
    : COLOR_BLACK;
  if (points.size() > 1) {
    const Pen pen(pen_width, curve_color);
    canvas.Select(pen);
    canvas.DrawPolyline(points.data(), points.size());
  }

  /* the glider, at the end of the curve */
  const Brush brush(curve_color);
  canvas.Select(brush);
  canvas.SelectNullPen();
  canvas.DrawCircle(points.back(), pen_width * 3 / 2);
}

void
ShowLiteFlightPage() noexcept
{
  LitePage page(C_("Lite menu", "My flight"));
  using Style = LiteTileRenderer::Style;

  page.AddInfoPair([](LiteRow &row){
    row.title = _("Flight time");
    const auto &flight = CommonInterface::Calculated().flight;
    if (flight.flight_time.count() > 0) {
      const auto minutes = std::chrono::duration_cast<std::chrono::minutes>
        (flight.flight_time).count();
      /* "1:12 h": the unit after the last space is drawn small */
      row.value.Format("%u:%02u h", unsigned(minutes / 60),
                       unsigned(minutes % 60));
    } else
      row.value = "—";
  }, [](LiteRow &row){
    row.title = _("Distance");
    const auto &result =
      CommonInterface::Calculated().contest_stats.GetResult();
    if (result.distance > 0)
      FormatUserDistanceSmart(result.distance, row.value.buffer());
    else
      row.value = "—";
  });

  page.AddInfoPair([](LiteRow &row){
    row.title = C_("Lite menu", "Max. altitude");
    row.value = "—";
    if (const FlightStatistics *fs = GetFlightStatistics()) {
      const std::lock_guard lock{fs->mutex};
      if (!fs->altitude.IsEmpty())
        FormatUserAltitude(fs->altitude.GetMaxY(), row.value.buffer());
    }
  }, [](LiteRow &row){
    row.title = C_("Lite menu", "Best thermal");
    row.value = "—";
    if (const FlightStatistics *fs = GetFlightStatistics()) {
      const std::lock_guard lock{fs->mutex};
      if (!fs->thermal_average.IsEmpty())
        FormatUserVerticalSpeed(fs->thermal_average.GetMaxY(),
                                row.value.buffer(), true, false);
    }
  });

  const Font &label_font = UIGlobals::GetDialogLook().small_font_bold;
  page.AddBlock([&label_font](Canvas &canvas, const PixelRect &rc){
    DrawLiteBarogram(canvas, rc, label_font);
  }, 2);

#ifdef HAVE_HTTP
  page.AddAction(C_("Lite menu", "Send the flight"), LiteIcon::UPLOAD,
                 Style::PRIMARY, []{ ShowUploadFlightList(); });
#endif

  page.AddAction(C_("Lite menu", "Export the IGC files"), LiteIcon::NONE,
                 Style::SOFT, []{ ShowExportFlightsDialog(); });

  page.AddLink([](LiteRow &row){
    row.title = C_("Lite menu", "Detailed analysis");
    row.detail = C_("Lite menu", "Climb, task, contest, wind");
    row.icon = LiteIcon::CHART;
    row.icon_color = FLIGHT_ICON_COLOR;
    row.icon_background = FLIGHT_ICON_BACKGROUND;
    row.trailing = LiteRow::Trailing::CHEVRON;
  }, []{ InputEvents::eventAnalysis(""); });

  page.Run();
}

/**
 * Use a set of units of Units::Store, as the "Preset" of the units
 * configuration does, and save it in the profile.
 */
static void
ApplyLiteUnitsPreset(unsigned i) noexcept
{
  UnitSetting &config = CommonInterface::SetUISettings().format.units;
  config = Units::Store::Read(i);

  Profile::Set(ProfileKeys::DistanceUnitsValue,
               unsigned(config.distance_unit));
  Profile::Set(ProfileKeys::AltitudeUnitsValue,
               unsigned(config.altitude_unit));
  Profile::Set(ProfileKeys::TemperatureUnitsValue,
               unsigned(config.temperature_unit));
  Profile::Set(ProfileKeys::SpeedUnitsValue, unsigned(config.speed_unit));
  Profile::Set(ProfileKeys::LiftUnitsValue,
               unsigned(config.vertical_speed_unit));
  Profile::Set(ProfileKeys::TaskSpeedUnitsValue,
               unsigned(config.task_speed_unit));
  Profile::Set(ProfileKeys::PressureUnitsValue,
               unsigned(config.pressure_unit));
  Profile::Set(ProfileKeys::WingLoadingUnitValue,
               unsigned(config.wing_loading_unit));
  Profile::Set(ProfileKeys::MassUnitValue, unsigned(config.mass_unit));
  Profile::Set(ProfileKeys::RotationUnitValue,
               unsigned(config.rotation_unit));
  Profile::Save();

  Units::SetConfig(config);
  InfoBoxManager::SetDirty();
  CommonInterface::main_window->FullRedraw();
}

/**
 * The units of a preset, e.g. "m, km/h, m/s, km".
 */
static void
FormatLiteUnits(StaticString<64> &dest, const UnitSetting &units) noexcept
{
  dest.Format("%s, %s, %s, %s",
              Units::GetUnitName(units.altitude_unit),
              Units::GetUnitName(units.speed_unit),
              Units::GetUnitName(units.vertical_speed_unit),
              Units::GetUnitName(units.distance_unit));
}

static void
ShowLiteUnitsPage() noexcept
{
  LitePage page(_("Units"));

  for (unsigned i = 0; i < Units::Store::Count(); ++i)
    page.AddLink([i](LiteRow &row){
      row.title = gettext(Units::Store::GetName(i));
      FormatLiteUnits(row.detail, Units::Store::Read(i));
      SetLiteSettingsIcon(row, LiteIcon::RULER);
      if (Units::Store::EqualsPresetUnits(CommonInterface::GetUISettings()
                                          .format.units) == i + 1)
        row.trailing = LiteRow::Trailing::CHECK;
    }, [i]{ ApplyLiteUnitsPreset(i); });

  page.AddLink([](LiteRow &row){
    row.title = _("Custom");
    const UnitSetting &units = CommonInterface::GetUISettings().format.units;
    if (Units::Store::EqualsPresetUnits(units) == 0)
      FormatLiteUnits(row.detail, units);
    else
      row.detail = C_("Lite menu", "Choose each unit");
    SetLiteSettingsIcon(row, LiteIcon::GEAR);
    row.trailing = LiteRow::Trailing::CHEVRON;
  }, []{ dlgConfigurationShowPage(CreateUnitsConfigPanel); });

  page.Run();
}

static void
SaveLiteVarioSound() noexcept
{
  const auto &settings = CommonInterface::GetUISettings().sound.vario;
  AudioVarioGlue::Configure(settings);
  Profile::Set(ProfileKeys::SoundAudioVario, settings.enabled);
  Profile::Set(ProfileKeys::SoundVolume, unsigned(settings.volume));
  Profile::Save();
}

static void
ShowLiteSoundPage() noexcept
{
  LitePage page(C_("Lite menu", "Sounds and alerts"));

  page.AddSwitch(C_("Lite menu", "Vario sound"),
                 C_("Lite menu", "Beeps when climbing"),
                 []{
                   return CommonInterface::GetUISettings().sound.vario
                     .enabled;
                 },
                 []{
                   auto &settings = CommonInterface::SetUISettings()
                     .sound.vario;
                   settings.enabled = !settings.enabled;
                   SaveLiteVarioSound();
                 });

  page.AddStepper(_("Volume"),
                  [](LiteRow &row){
                    row.value.Format("%u %%",
                                     unsigned(CommonInterface::GetUISettings()
                                              .sound.vario.volume));
                  },
                  []{
                    auto &settings = CommonInterface::SetUISettings()
                      .sound.vario;
                    settings.volume = settings.volume > 10
                      ? settings.volume - 10
                      : 0;
                    SaveLiteVarioSound();
                  },
                  []{
                    auto &settings = CommonInterface::SetUISettings()
                      .sound.vario;
                    settings.volume = std::min(settings.volume + 10, 100);
                    SaveLiteVarioSound();
                  },
                  []{
                    return CommonInterface::GetUISettings().sound.vario
                      .enabled;
                  });

#ifdef HAVE_PCM_PLAYER
  page.AddLink(LiteLinkRow(C_("Lite menu", "All sound settings"),
                           LiteIcon::GEAR,
                           [](LiteRow &row){
                             row.detail = C_("Lite menu",
                                             "Tones, dead band, mode");
                           }),
               []{ dlgConfigurationShowPage(CreateAudioConfigPanel); });
#endif

  page.Run();
}

/**
 * The names of the files configured under @p key, e.g.
 * "France.cup, Alpes.cup".
 */
static void
FormatLiteFileNames(StaticString<64> &dest, std::string_view key,
                    FileType type) noexcept
{
  dest.clear();
  for (const auto &path : Profile::GetMultiplePaths(key,
                                                    GetFileTypePatterns(type))) {
    if (!dest.empty())
      dest.append(", ");
    dest.append(path.GetBase().c_str());
  }

  if (dest.empty())
    dest = C_("Lite menu", "No file");
}

static void
ShowLiteSiteFilesPage() noexcept
{
  LitePage page(C_("Lite menu", "Site files"));

  page.AddInfo([](LiteRow &row){
    row.title = _("Map database");
    const auto path = Profile::GetPath(ProfileKeys::MapFile);
    if (path != nullptr)
      row.detail = path.GetBase().c_str();
    else
      row.detail = C_("Lite menu", "No file");
    SetLiteSettingsIcon(row, LiteIcon::FOLDER);
  });

  page.AddInfo([](LiteRow &row){
    row.title = _("Waypoints");
    FormatLiteFileNames(row.detail, ProfileKeys::WaypointFileList,
                        FileType::WAYPOINT);
    SetLiteSettingsIcon(row, LiteIcon::FOLDER);
  });

  page.AddInfo([](LiteRow &row){
    row.title = _("Airspaces");
    FormatLiteFileNames(row.detail, ProfileKeys::AirspaceFileList,
                        FileType::AIRSPACE);
    SetLiteSettingsIcon(row, LiteIcon::FOLDER);
  });

  using Style = LiteTileRenderer::Style;
#ifdef HAVE_DOWNLOAD_MANAGER
  page.AddAction(C_("Lite menu", "Download files"), LiteIcon::NONE,
                 Style::PRIMARY, []{ ShowFileManager(); });
#endif

  page.AddAction(C_("Lite menu", "Choose the files"), LiteIcon::NONE,
                 Style::SOFT,
                 []{ dlgConfigurationShowPage(CreateSiteConfigPanel); });

  page.Run();
}

/**
 * The state of a device, in the words of the device list.
 */
static const char *
GetLiteDeviceState(const DeviceConfig &config,
                   const DeviceDescriptor *device) noexcept
{
  if (config.IsDisabled())
    return _("Disabled");

  if (is_simulator() || !config.IsAvailable())
    return _("N/A");

  if (device == nullptr)
    return _("Not connected");

  if (device->IsAlive())
    return _("Connected");

  switch (device->GetState()) {
  case PortState::READY:
    return _("No data");

  case PortState::FAILED:
    return _("Error");

  case PortState::LIMBO:
    break;
  }

  return _("Connecting...");
}

static const DeviceDescriptor *
GetLiteDevice(unsigned i) noexcept
{
  return backend_components != nullptr && backend_components->devices
    ? &(*backend_components->devices)[i]
    : nullptr;
}

/**
 * The name of device @p i: its driver, else its port, else its
 * letter, as in the device list.
 */
static void
FormatLiteDeviceName(StaticString<64> &dest, unsigned i,
                     const DeviceConfig &config) noexcept
{
  char buffer[64];
  const char *port_name = config.GetPortName(buffer, std::size(buffer));
  const char *driver_name = config.UsesDriver()
    ? FindDriverDisplayName(config.driver_name)
    : nullptr;

  if (driver_name != nullptr && *driver_name != '\0')
    dest = driver_name;
  else if (port_name != nullptr && *port_name != '\0')
    dest = port_name;
  else
    dest.Format(C_("Lite menu", "Device %c"), char('A' + i));
}

/**
 * The port of device @p i, if its name does not show it already, and
 * its state, e.g. "/dev/ttyUSB0 · Connected".
 */
static void
FormatLiteDeviceDetail(StaticString<64> &dest, unsigned i,
                       const DeviceConfig &config) noexcept
{
  dest.clear();

  char buffer[64];
  const char *port_name = config.GetPortName(buffer, std::size(buffer));
  const char *driver_name = config.UsesDriver()
    ? FindDriverDisplayName(config.driver_name)
    : nullptr;
  if (driver_name != nullptr && *driver_name != '\0' &&
      port_name != nullptr && *port_name != '\0') {
    dest = port_name;
    dest.append(" · ");
  }

  dest.append(GetLiteDeviceState(config, GetLiteDevice(i)));
}


static void
ShowLiteDevicesPage() noexcept
{
  LitePage page(C_("Lite menu", "Instruments"));

  for (unsigned i = 0; i < NUMDEV; ++i)
    page.AddLink([i](LiteRow &row){
      const DeviceConfig &config =
        CommonInterface::GetSystemSettings().devices[i];
      const DeviceDescriptor *device = GetLiteDevice(i);
      FormatLiteDeviceName(row.title, i, config);
      FormatLiteDeviceDetail(row.detail, i, config);

      const bool alive = device != nullptr && device->IsAlive();
      row.icon = LiteIcon::PLUG;
      row.icon_color = alive ? COLOR_WHITE : SETTINGS_ICON_COLOR;
      /* green with a text: never the colour alone */
      row.icon_background = alive
        ? Color(0x16, 0xa3, 0x4a)
        : COLOR_SEPARATOR;
      row.trailing = LiteRow::Trailing::CHEVRON;
    }, []{ InputEvents::eventDevice("list"); }, [i]{
      return !CommonInterface::GetSystemSettings().devices[i].IsDisabled();
    });

  page.AddInfo([](LiteRow &row){
    row.title = C_("Lite menu", "No instrument");
    row.detail = C_("Lite menu", "Add one in the device list");
    SetLiteSettingsIcon(row, LiteIcon::PLUG);
  }, []{
    const auto &devices = CommonInterface::GetSystemSettings().devices;
    return std::all_of(devices.begin(), devices.end(),
                       [](const DeviceConfig &config){
                         return config.IsDisabled();
                       });
  });

  page.AddAction(C_("Lite menu", "Manage the devices"), LiteIcon::NONE,
                 LiteTileRenderer::Style::PRIMARY,
                 []{ InputEvents::eventDevice("list"); });

  page.Run();
}

static void
ShowLitePilotPage() noexcept
{
  LitePage page(C_("Lite menu", "Pilot"));

  page.AddLink([](LiteRow &row){
    row.title = _("Pilot name");
    const auto &name = CommonInterface::GetComputerSettings().logger
      .pilot_name;
    if (name.empty())
      row.detail = C_("Lite menu", "To be filled in");
    else
      row.detail = name.c_str();
    SetLiteSettingsIcon(row, LiteIcon::GLIDER);
    row.trailing = LiteRow::Trailing::CHEVRON;
  }, []{
    auto &name = CommonInterface::SetComputerSettings().logger.pilot_name;
    StaticString<64> buffer(name.c_str());
    if (!LiteTextEntry(buffer, _("Pilot name")))
      return;

    name = buffer.c_str();
    Profile::Set(ProfileKeys::PilotName, name.c_str());
    Profile::Save();
  });

  page.AddStepper(C_("Lite menu", "Crew weight"),
                  [](LiteRow &row){
                    FormatUserMass(GetGlidePolar().GetCrewMass(),
                                   row.value.buffer());
                  },
                  []{
                    const double crew = GetGlidePolar().GetCrewMass();
                    ActionInterface::SetCrewMass(std::max(crew - 5, 0.));
                    FlushSession();
                  },
                  []{
                    const double crew = GetGlidePolar().GetCrewMass();
                    ActionInterface::SetCrewMass(std::min(crew + 5, 300.));
                    FlushSession();
                  });

  page.Run();
}

static void
ShowLiteAboutPage() noexcept
{
  LitePage page(C_("Lite menu", "About"));

  static StaticString<64> version;
  version.Format("XCSoar Lite · %s", XCSoar_VersionString);
  page.AddInfo([](LiteRow &row){
    row.title = version.c_str();
    row.detail = C_("Lite menu", "Free software, GNU GPL licence");
    SetLiteSettingsIcon(row, LiteIcon::INFO);
  });

  page.AddText(C_("Lite menu",
                  "XCSoar Lite is a simpler interface for XCSoar. "
                  "It helps to keep track of the situation: it replaces "
                  "neither the chart, nor the radio, nor the judgement "
                  "of the pilot."),
               2);

  page.AddAction(C_("Lite menu", "Credits and licence"), LiteIcon::NONE,
                 LiteTileRenderer::Style::SOFT,
                 []{ InputEvents::eventCredits(""); });

  page.Run();
}

static bool
HasLargeValues() noexcept
{
  return CommonInterface::GetUISettings().info_boxes.large_values;
}

static void
SetLargeValues(bool large) noexcept
{
  CommonInterface::SetUISettings().info_boxes.large_values = large;
  Profile::Set(ProfileKeys::InfoBoxLargeValues, large);
  CommonInterface::main_window->ReinitialiseLook();
}

static void
ShowLiteScreenPage() noexcept
{
  LitePage page(C_("Lite menu", "Screen"));

  page.AddHeader(C_("Lite menu", "Size of the values"));
  page.AddSegmented(C_("Lite menu", "Normal"), C_("Lite menu", "Large"),
                    HasLargeValues, SetLargeValues);

  page.AddLink(LiteLinkRow(C_("Lite menu", "Orientation and brightness"),
                           LiteIcon::SCREEN),
               []{ dlgConfigurationShowPage(CreateDisplayConfigPanel); });

  page.AddLink(LiteLinkRow(C_("Lite menu", "InfoBox sets"), LiteIcon::GRID,
                           [](LiteRow &row){
    row.detail = C_("Lite menu", "Which values each flight phase shows");
  }), ShowLiteInfoBoxSetsPage);

  page.Run();
}

void
ShowLiteAllFunctions() noexcept
{
  const auto *menu = InputEvents::GetMenu("RemoteStick");
  if (menu == nullptr)
    return;

  const int event = ShowLiteFunctionList(*menu);
  if (event >= 0)
    InputEvents::ProcessEvent(event);
}

void
ShowLiteSettingsPage() noexcept
{
  LitePage page(C_("Lite menu", "Settings"));

  page.AddLink(LiteLinkRow(_("Units"), LiteIcon::RULER, [](LiteRow &row){
    const unsigned preset = Units::Store::EqualsPresetUnits(
      CommonInterface::GetUISettings().format.units);
    row.detail = preset > 0
      ? gettext(Units::Store::GetName(preset - 1))
      : _("Custom");
  }), ShowLiteUnitsPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "Sounds and alerts"),
                           LiteIcon::BELL, [](LiteRow &row){
    const auto &vario = CommonInterface::GetUISettings().sound.vario;
    if (vario.enabled)
      row.detail.Format(C_("Lite menu", "Vario sound on, volume %u %%"),
                        unsigned(vario.volume));
    else
      row.detail = C_("Lite menu", "Vario sound off");
  }), ShowLiteSoundPage, []{ return AudioVarioGlue::HaveAudioVario(); });

  page.AddLink(LiteLinkRow(C_("Lite menu", "Screen"), LiteIcon::SCREEN,
                           [](LiteRow &row){
    row.detail = HasLargeValues()
      ? C_("Lite menu", "Large values")
      : C_("Lite menu", "Normal values");
  }), ShowLiteScreenPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "Site files"), LiteIcon::FOLDER,
                           [](LiteRow &row){
    const auto path = Profile::GetPath(ProfileKeys::MapFile);
    if (path != nullptr)
      row.detail = path.GetBase().c_str();
    else
      row.detail = C_("Lite menu", "Map, waypoints, airspaces");
  }), ShowLiteSiteFilesPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "Instruments"), LiteIcon::PLUG,
                           [](LiteRow &row){
    const auto &devices = CommonInterface::GetSystemSettings().devices;
    for (unsigned i = 0; i < NUMDEV; ++i) {
      if (devices[i].IsDisabled())
        continue;

      StaticString<64> name;
      FormatLiteDeviceName(name, i, devices[i]);
      row.detail.Format("%s · %s", name.c_str(),
                        GetLiteDeviceState(devices[i], GetLiteDevice(i)));
      return;
    }

    row.detail = C_("Lite menu", "No instrument");
  }), ShowLiteDevicesPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "Pilot"), LiteIcon::GLIDER,
                           [](LiteRow &row){
    const auto &name = CommonInterface::GetComputerSettings().logger
      .pilot_name;
    row.detail = name.empty()
      ? C_("Lite menu", "Name, weight")
      : name.c_str();
  }), ShowLitePilotPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "About"), LiteIcon::INFO),
               ShowLiteAboutPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "All settings"), LiteIcon::GEAR,
                           [](LiteRow &row){
    row.detail = C_("Lite menu", "The full configuration of XCSoar");
  }), []{ SystemConfiguration(); });

  /* a function acts on the map: close this page first */
  static constexpr int mrFunctions = 101;
  page.AddLink(LiteLinkRow(C_("Lite menu", "All functions"), LiteIcon::GRID,
                           [](LiteRow &row){
    row.detail = C_("Lite menu", "Every function of XCSoar, by theme");
  }), [&page]{ page.SetModalResult(mrFunctions); });

  if (page.Run() == mrFunctions) {
    page.Hide();
    ShowLiteAllFunctions();
  }
}

/**
 * The quality of the GPS fix, e.g. "3D".
 */
static const char *
GetLiteFixName(const NMEAInfo &basic) noexcept
{
  if (!basic.alive)
    return _("Disconnected");

  if (!basic.location_available)
    return C_("Lite menu", "No fix");

  if (basic.gps.fix_quality_available &&
      basic.gps.fix_quality == FixQuality::DGPS)
    return "DGPS";

  return basic.gps_altitude_available ? "3D" : "2D";
}

/**
 * Where the position comes from: the simulator, a replay, the
 * internal GPS or an instrument.
 */
static const char *
GetLiteGpsSource(const NMEAInfo &basic) noexcept
{
  if (basic.gps.simulator)
    return C_("Lite menu", "Simulator");

  if (basic.gps.replay)
    return C_("Lite menu", "Replay");

  if (basic.gps.nonexpiring_internal_gps)
    return C_("Lite menu", "Internal");

  return C_("Lite menu", "Instrument");
}

static void
FormatLiteGpsSummary(StaticString<64> &dest) noexcept
{
  const NMEAInfo &basic = CommonInterface::Basic();
  if (basic.gps.satellites_used_available && basic.alive)
    dest.Format(C_("Lite menu", "Fix %s, %d satellites"),
                GetLiteFixName(basic), basic.gps.satellites_used);
  else if (basic.alive && basic.location_available)
    dest.Format(C_("Lite menu", "Fix %s"), GetLiteFixName(basic));
  else
    dest = GetLiteFixName(basic);
}

static void
ShowLiteGpsPage() noexcept
{
  LitePage page(C_("Lite menu", "GPS status"));

  page.AddInfoPair([](LiteRow &row){
    row.title = C_("Lite menu", "Fix");
    row.value = GetLiteFixName(CommonInterface::Basic());
  }, [](LiteRow &row){
    row.title = _("Satellites");
    const NMEAInfo &basic = CommonInterface::Basic();
    if (basic.alive && basic.gps.satellites_used_available)
      row.value.Format("%d", basic.gps.satellites_used);
    else
      row.value = "—";
  });

  page.AddInfoPair([](LiteRow &row){
    row.title = "HDOP";
    const NMEAInfo &basic = CommonInterface::Basic();
    if (basic.alive && basic.location_available && basic.gps.hdop > 0)
      row.value.Format("%.1f", basic.gps.hdop);
    else
      row.value = "—";
  }, [](LiteRow &row){
    row.title = C_("Lite menu", "Source");
    row.value = GetLiteGpsSource(CommonInterface::Basic());
  });

  page.AddInfo([](LiteRow &row){
    row.title = _("Location");
    const NMEAInfo &basic = CommonInterface::Basic();
    if (basic.location_available)
      FormatGeoPoint(basic.location, row.detail.buffer(),
                     row.detail.capacity(),
                     CommonInterface::GetUISettings().format
                     .coordinate_format);
    else
      row.detail = "—";
    SetLiteSettingsIcon(row, LiteIcon::LANDABLE);
  });

  page.AddInfo([](LiteRow &row){
    row.title = C_("Lite menu", "GPS altitude");
    const NMEAInfo &basic = CommonInterface::Basic();
    if (basic.gps_altitude_available)
      FormatUserAltitude(basic.gps_altitude, row.detail.buffer());
    else
      row.detail = "—";
    SetLiteSettingsIcon(row, LiteIcon::SATELLITE);
  });

  page.Run();
}

/** the traffic rows of the "FLARM traffic" page */
static constexpr unsigned LITE_TRAFFIC_ROWS = 10;

static const FlarmTraffic *
GetLiteTraffic(unsigned i) noexcept
{
  const auto &list = CommonInterface::Basic().flarm.traffic.list;
  return i < list.size() ? &list[i] : nullptr;
}

static void
FormatLiteTrafficRow(LiteRow &row, const FlarmTraffic &traffic) noexcept
{
  if (const char *callsign = FlarmDetails::LookupCallsign(traffic.id);
      callsign != nullptr && *callsign != '\0')
    row.title = callsign;
  else if (traffic.HasName())
    row.title = traffic.name.c_str();
  else {
    char id[10];
    traffic.id.Format(id);
    row.title = id;
  }

  if (traffic.location_available) {
    row.detail.Format("%s · %s",
                      FormatUserDistanceSmart(traffic.distance).c_str(),
                      FormatBearing(traffic.Bearing()).c_str());
    UseLanguageDecimalSeparator(row.detail.buffer());
  } else
    row.detail = FlarmTraffic::GetTypeString(traffic.type);

  if (traffic.altitude_available)
    FormatRelativeUserAltitude(traffic.relative_altitude,
                               row.right.buffer());

  row.icon = LiteIcon::TRAFFIC;
  row.icon_color = traffic.HasAlarm() ? COLOR_WHITE : SETTINGS_ICON_COLOR;
  row.icon_background = traffic.HasAlarm()
    ? Color(0xe1, 0x1d, 0x48)
    : SETTINGS_ICON_BACKGROUND;
  row.trailing = LiteRow::Trailing::CHEVRON;
}

static void
FormatLiteTrafficSummary(StaticString<64> &dest) noexcept
{
  const auto &flarm = CommonInterface::Basic().flarm;
  if (!flarm.status.available)
    dest = C_("Lite menu", "No FLARM connected");
  else if (flarm.traffic.list.empty())
    dest = C_("Lite menu", "No traffic nearby");
  else
    dest.Format(C_("Lite menu", "Aircraft nearby: %u"),
                unsigned(flarm.traffic.list.size()));
}

static void
ShowLiteTrafficPage() noexcept
{
  LitePage page(C_("Lite menu", "FLARM traffic"));

  for (unsigned i = 0; i < LITE_TRAFFIC_ROWS; ++i)
    page.AddLink([i](LiteRow &row){
      if (const FlarmTraffic *traffic = GetLiteTraffic(i))
        FormatLiteTrafficRow(row, *traffic);
    }, [i]{
      if (const FlarmTraffic *traffic = GetLiteTraffic(i))
        (void)dlgFlarmTrafficDetailsShowModal(traffic->id);
    }, [i]{ return GetLiteTraffic(i) != nullptr; });

  page.AddInfo([](LiteRow &row){
    FormatLiteTrafficSummary(row.title);
    row.icon = LiteIcon::TRAFFIC;
    row.icon_color = SETTINGS_ICON_COLOR;
    row.icon_background = SETTINGS_ICON_BACKGROUND;
  }, []{ return GetLiteTraffic(0) == nullptr; });

  page.AddAction(C_("Lite menu", "FLARM radar"), LiteIcon::NONE,
                 LiteTileRenderer::Style::SOFT,
                 []{ InputEvents::eventFlarmTraffic(""); });

  page.Run();
}

static void
ShowLiteWeatherPage() noexcept
{
  LitePage page(C_("Lite menu", "Weather"));

  page.AddInfoPair([](LiteRow &row){
    row.title = _("Wind");
    const DerivedInfo &calculated = CommonInterface::Calculated();
    if (calculated.wind_available)
      FormatUserWindSpeed(calculated.wind.norm, row.value.buffer(),
                          true, false);
    else
      row.value = "—";
  }, [](LiteRow &row){
    row.title = C_("Lite menu", "Direction");
    const DerivedInfo &calculated = CommonInterface::Calculated();
    if (calculated.wind_available)
      FormatBearing(row.value.buffer(), row.value.capacity(),
                    calculated.wind.bearing);
    else
      row.value = "—";
  });

  page.AddInfoPair([](LiteRow &row){
    row.title = C_("Lite menu", "Ceiling");
    row.value = "—";
    if (const FlightStatistics *fs = GetFlightStatistics()) {
      const std::lock_guard lock{fs->mutex};
      if (!fs->altitude_ceiling.IsEmpty())
        FormatUserAltitude(fs->GetMaxWorkingHeight(), row.value.buffer());
    }
  }, [](LiteRow &row){
    row.title = _("QNH");
    FormatUserPressure(CommonInterface::GetComputerSettings().pressure,
                       row.value.buffer());
  });

  using Style = LiteTileRenderer::Style;
  page.AddAction(C_("Lite menu", "Set the wind"), LiteIcon::NONE,
                 Style::SOFT, []{ InputEvents::eventSetup("Wind"); });
  page.AddAction(C_("Lite menu", "Weather maps"), LiteIcon::NONE,
                 Style::SOFT, []{ InputEvents::eventWeather(""); });

  page.Run();
}

static void
ShowLiteHelpPage() noexcept
{
  LitePage page(C_("Lite menu", "Help"));

  page.AddText(C_("Lite menu",
                  "Touch Menu for everything else. Touch an InfoBox to "
                  "set it or replace it. Go to chooses a destination; "
                  "its values show at the bottom."),
               2);

  using Style = LiteTileRenderer::Style;
  page.AddAction(_("Quick Guide"), LiteIcon::NONE, Style::SOFT,
                 []{ InputEvents::eventQuickGuide(""); });
  page.AddAction(C_("Lite menu", "Gestures"), LiteIcon::NONE, Style::SOFT,
                 []{ InputEvents::eventGestureHelp(""); });

  page.Run();
}

void
ShowLiteInfoPage() noexcept
{
  LitePage page(C_("Lite menu", "Info"));

  page.AddLink(LiteLinkRow(C_("Lite menu", "GPS status"),
                           LiteIcon::SATELLITE,
                           [](LiteRow &row){
                             FormatLiteGpsSummary(row.detail);
                           }),
               ShowLiteGpsPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "FLARM traffic"),
                           LiteIcon::TRAFFIC,
                           [](LiteRow &row){
                             FormatLiteTrafficSummary(row.detail);
                           }),
               ShowLiteTrafficPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "Weather"), LiteIcon::CLOUD,
                           [](LiteRow &row){
    const DerivedInfo &calculated = CommonInterface::Calculated();
    if (calculated.wind_available)
      row.detail.Format(C_("Lite menu", "Wind %s, %s"),
                        FormatUserWindSpeed(calculated.wind.norm,
                                            true, false).c_str(),
                        FormatBearing(calculated.wind.bearing).c_str());
    else
      row.detail = C_("Lite menu", "Wind, ceiling, QNH");
  }), ShowLiteWeatherPage);

  page.AddLink(LiteLinkRow(C_("Lite menu", "Help"), LiteIcon::INFO,
                           [](LiteRow &row){
    row.detail = C_("Lite menu", "How to use the app");
  }), ShowLiteHelpPage);

  page.AddLink(LiteLinkRow(_("Status"), LiteIcon::GRID, [](LiteRow &row){
    row.detail = C_("Lite menu", "Flight, system, task, times");
  }), []{ InputEvents::eventStatus("all"); });

  page.AddLink(LiteLinkRow(_("Checklist"), LiteIcon::CHECK),
               []{ InputEvents::eventChecklist(""); });

  page.Run();
}

/**
 * The InfoBoxes offered first when one is replaced; the full picker
 * has the others.
 */
static constexpr InfoBoxFactory::Type lite_infobox_types[] = {
  InfoBoxFactory::NavAltitude,
  InfoBoxFactory::e_HeightAGL,
  InfoBoxFactory::e_Thermal_30s,
  InfoBoxFactory::e_Thermal_Gain,
  InfoBoxFactory::e_Speed_GPS,
  InfoBoxFactory::e_WindSpeed_Est,
  InfoBoxFactory::e_WP_AltDiff,
  InfoBoxFactory::e_WP_GR,
  InfoBoxFactory::e_WP_Distance,
  InfoBoxFactory::e_MacCready,
  InfoBoxFactory::e_Home,
  InfoBoxFactory::e_TimeLocal,
  InfoBoxFactory::e_TimeSinceTakeoff,
};

/**
 * Let the pilot choose the InfoBox for a slot.
 *
 * @return true if another one was chosen
 */
static bool
ShowLiteInfoBoxChoice(InfoBoxFactory::Type &type) noexcept
{
  LitePage page(C_("Lite menu", "Choose an InfoBox"));
  const InfoBoxFactory::Type old_type = type;

  for (const auto i : lite_infobox_types)
    page.AddLink([i, old_type](LiteRow &row){
      /* the name on the box itself, then the longer one */
      row.title = gettext(InfoBoxFactory::GetCaption(i));
      row.detail = gettext(InfoBoxFactory::GetName(i));
      if (row.detail == row.title.c_str())
        row.detail.clear();
      if (i == old_type)
        row.trailing = LiteRow::Trailing::CHECK;
    }, [&page, &type, i]{
      type = i;
      page.SetModalResult(mrOK);
    });

  page.AddLink(LiteLinkRow(C_("Lite menu", "All InfoBoxes"), LiteIcon::GRID,
                           [](LiteRow &row){
    row.detail = C_("Lite menu", "The full list, by theme");
  }), [&page, &type]{
    if (InfoBoxPicker(C_("Lite menu", "Choose an InfoBox"), type))
      page.SetModalResult(mrOK);
  });

  return page.Run() == mrOK && type != old_type;
}

bool
IsLiteWaypointInfoBox(InfoBoxFactory::Type type) noexcept
{
  switch (type) {
  case InfoBoxFactory::e_WP_Name:
  case InfoBoxFactory::e_WP_Distance:
  case InfoBoxFactory::e_WP_AltDiff:
  case InfoBoxFactory::e_WP_AltReq:
  case InfoBoxFactory::e_WP_MC0AltDiff:
  case InfoBoxFactory::e_WP_GR:
  case InfoBoxFactory::e_WP_H:
  case InfoBoxFactory::e_WP_Time:
  case InfoBoxFactory::e_WP_TimeLocal:
    return true;

  default:
    return false;
  }
}

bool
ShowLiteInfoBoxPage(unsigned id, const InfoBoxPanel *panels) noexcept
{
  /* the set on the screen now: the flight phase may change while the
     page is open */
  const unsigned panel_index = CommonInterface::GetUIState().panel_index;
  auto &panel = InfoBoxManager::GetPanel(panel_index);
  const InfoBoxFactory::Type type = panel.contents[id];

  /** the page closes before the other dialog opens on the map */
  static constexpr int mrOptions = 102, mrDetails = 103;

  int result;
  {
    LitePage page(gettext(InfoBoxFactory::GetCaption(type)));

    /* a setting speaks for itself; the others are explained */
    bool adjustable = true;

    switch (type) {
    case InfoBoxFactory::e_MacCready:
      AddLiteMacCreadyRows(page);
      break;

    case InfoBoxFactory::NavAltitude:
    case InfoBoxFactory::e_H_Baro:
    case InfoBoxFactory::e_H_QFE:
    case InfoBoxFactory::e_QNH:
      AddLiteQnhRow(page);
      break;

    case InfoBoxFactory::e_WindSpeed_Est:
    case InfoBoxFactory::e_WindBearing_Est:
    case InfoBoxFactory::WIND_ARROW:
      page.AddAction(C_("Lite menu", "Set the wind"), LiteIcon::NONE,
                     LiteTileRenderer::Style::PRIMARY,
                     []{ InputEvents::eventSetup("Wind"); });
      break;

    default:
      adjustable = false;
      break;
    }

    if (const char *description = InfoBoxFactory::GetDescription(type);
        !adjustable && description != nullptr) {
      const char *text = gettext(description);
      /* about 36 characters on a line, two lines and a half on a row */
      page.AddText(text, std::clamp(unsigned(strlen(text)) / 80 + 1,
                                    2u, 8u));
    }

    if (IsLiteWaypointInfoBox(type))
      page.AddAction(C_("Lite menu", "Frequency and information"),
                     LiteIcon::NONE, LiteTileRenderer::Style::SOFT,
                     [&page]{ page.SetModalResult(mrDetails); });

    page.AddHeader([&panel](StaticString<64> &dest){
      dest.Format("%s · %s", C_("Lite menu", "This box"),
                  gettext(panel.name));
    });

    page.AddLink(LiteLinkRow(C_("Lite menu", "Replace this InfoBox"),
                             LiteIcon::GRID),
                 [&page, &panel, id, panel_index]{
      InfoBoxFactory::Type new_type = panel.contents[id];
      if (!ShowLiteInfoBoxChoice(new_type))
        return;

      panel.contents[id] = new_type;
      InfoBoxManager::Refresh();
      InfoBoxManager::SavePanel(panel_index);
      page.SetModalResult(mrOK);
    });

    if (panels != nullptr)
      page.AddLink(LiteLinkRow(C_("Lite menu", "More options"),
                               LiteIcon::GEAR),
                   [&page]{ page.SetModalResult(mrOptions); });

    result = page.Run();
  }

  if (result == mrOptions)
    dlgInfoBoxAccessShowModeless(id, panels);

  return result == mrDetails;
}
