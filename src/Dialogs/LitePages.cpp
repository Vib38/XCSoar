// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "LitePages.hpp"
#include "ActionInterface.hpp"
#include "BackendComponents.hpp"
#include "Components.hpp"
#include "DataComponents.hpp"
#include "Dialogs/Waypoint/GetWaypointReachability.hpp"
#include "Dialogs/Waypoint/WaypointDialogs.hpp"
#include "Engine/Task/TaskManager.hpp"
#include "Engine/Task/Unordered/AlternateList.hpp"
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
#include "ui/event/PeriodicTimer.hpp"
#include "Form/VScrollPanel.hpp"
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
    };

    Button *card;
    Button *first = nullptr, *second = nullptr;
    std::function<bool()> visible;
    Kind kind = Kind::CARD;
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
   * A full-width button, like the prototype's actions below the
   * cards.
   */
  void AddAction(const char *label, LiteIcon icon,
                 LiteTileRenderer::Style style,
                 std::function<void()> action) noexcept;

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
  const char *const text;

public:
  LiteHeaderRenderer(const Font &_font, const char *_text) noexcept
    :font(_font), text(_text) {}

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState) const noexcept override {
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
  Button &label =
    AddButton(std::make_unique<LiteHeaderRenderer>(GetLook()
                                                   .small_font_bold,
                                                   text),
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
                    std::function<void()> action) noexcept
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
  rows.push_back({&button});
}

void
LitePage::Refresh() noexcept
{
  bool layout_changed = false;
  for (auto &row : rows) {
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
      ++n_cards;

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

    const int bottom = y + int(row.kind == Row::Kind::HEADER
                               ? section_height
                               : row_height);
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
 * "Airfield" or "Field", and the runway length where it is known.
 */
static void
FormatLiteFieldType(StaticString<64> &buffer,
                    const Waypoint &waypoint) noexcept
{
  buffer = waypoint.IsAirport()
    ? C_("Lite menu", "Airfield")
    : C_("Lite menu", "Field");

  if (waypoint.runway.IsLengthDefined()) {
    char length[32];
    FormatSmallUserDistance(length, waypoint.runway.GetLength());
    buffer.append(" \xc2\xb7 ");
    buffer.append(length);
  }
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
                   if (data_components != nullptr &&
                       data_components->waypoints != nullptr) {
                     ScopeSuspendAllThreads suspend;
                     data_components->waypoints->EraseTempGoto();
                   }

                   backend_components->protected_task_manager
                     ->DoGoto(waypoint);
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
      FormatLiteFieldType(type, *field.waypoint);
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
