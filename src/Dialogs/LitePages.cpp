// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "LitePages.hpp"
#include "ActionInterface.hpp"
#include "Asset.hpp"
#include "Form/Button.hpp"
#include "Form/Form.hpp"
#include "Formatter/UserUnits.hpp"
#include "Input/InputEvents.hpp"
#include "Interface.hpp"
#include "Language/Language.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Screen/Layout.hpp"
#include "UIGlobals.hpp"
#include "Units/Units.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/window/PaintWindow.hpp"

#include <boost/container/static_vector.hpp>

#include <algorithm>
#include <cmath>
#include <memory>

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
 * title, then a column of rows.  A row is a switch, a link to another
 * dialog, or a value with "-" and "+" buttons.
 */
class LitePage final : public WndForm {
  static constexpr unsigned MAX_ROWS = 10;

  struct Row {
    Button *card;
    Button *minus = nullptr, *plus = nullptr;
  };

  /* the windows are created in reverse paint order: a window created
     later is drawn below the ones created before */
  boost::container::static_vector<Button, 3 * MAX_ROWS + 1> buttons;
  boost::container::static_vector<Row, MAX_ROWS> rows;

  LitePageTitle title;

public:
  explicit LitePage(const char *_title) noexcept;

  /**
   * A row with a switch; @p toggle runs when it is touched.
   */
  void AddSwitch(const char *text, const char *detail,
                 std::function<bool()> get,
                 std::function<void()> toggle) noexcept;

  /**
   * A row that opens another dialog.
   */
  void AddLink(LiteRowRenderer::Content content,
               std::function<void()> action) noexcept;

  /**
   * A row with a value and "-" / "+" buttons.
   */
  void AddStepper(const char *text,
                  std::function<void(LiteRow &)> value,
                  std::function<void()> decrease,
                  std::function<void()> increase) noexcept;

  void Run() noexcept {
    LayoutRows();
    ShowModal();
  }

private:
  Button &AddButton(std::unique_ptr<ButtonRenderer> renderer,
                    std::function<void()> callback,
                    bool tab_stop=true) noexcept;

  /** the value of a setting changed: redraw the rows */
  void Refresh() noexcept {
    for (auto &row : rows)
      row.card->Invalidate();
  }

  unsigned GetStepperButtonWidth() const noexcept {
    return std::max(Layout::Scale(40u), Layout::GetMinimumControlHeight());
  }

  void LayoutRows() noexcept;
};

LitePage::LitePage(const char *_title) noexcept
  :WndForm(UIGlobals::GetDialogLook()),
   title(UIGlobals::GetDialogLook().heading1_font, _title)
{
  WndForm::Create(UIGlobals::GetMainWindow());
  SetFillsClient(true);

  const auto &look = GetLook();

  /* the back button */
  AddButton(std::make_unique<LiteTileRenderer>(look.bold_font, "",
                                               LiteIcon::BACK, COLOR_TEXT,
                                               LiteTileRenderer::Style::LIGHT,
                                               true),
            MakeModalResultCallback(mrCancel));

  title.Create(client_area, {0, 0, 1, 1});

  client_layout_function = [this]{ LayoutRows(); };
}

Button &
LitePage::AddButton(std::unique_ptr<ButtonRenderer> renderer,
                    std::function<void()> callback, bool tab_stop) noexcept
{
  WindowStyle style;
  if (tab_stop)
    style.TabStop();

  return buttons.emplace_back(client_area, PixelRect{0, 0, 1, 1}, style,
                              std::move(renderer), std::move(callback));
}

void
LitePage::AddSwitch(const char *text, const char *detail,
                    std::function<bool()> get,
                    std::function<void()> toggle) noexcept
{
  if (rows.size() >= rows.max_size())
    return;

  const auto &look = GetLook();
  auto content = [text, detail, get](LiteRow &row){
    row.title = text;
    row.detail = detail;
    row.trailing = get()
      ? LiteRow::Trailing::SWITCH_ON
      : LiteRow::Trailing::SWITCH_OFF;
  };

  Button &card =
    AddButton(std::make_unique<LiteRowRenderer>(look.bold_font,
                                                look.small_font,
                                                look.heading1_font,
                                                std::move(content)),
              [this, toggle]{ toggle(); Refresh(); });
  rows.push_back({&card});
}

void
LitePage::AddLink(LiteRowRenderer::Content content,
                  std::function<void()> action) noexcept
{
  if (rows.size() >= rows.max_size())
    return;

  const auto &look = GetLook();
  Button &card =
    AddButton(std::make_unique<LiteRowRenderer>(look.bold_font,
                                                look.small_font,
                                                look.heading1_font,
                                                std::move(content)),
              [this, action]{ action(); Refresh(); });
  rows.push_back({&card});
}

void
LitePage::AddStepper(const char *text,
                     std::function<void(LiteRow &)> value,
                     std::function<void()> decrease,
                     std::function<void()> increase) noexcept
{
  if (rows.size() >= rows.max_size())
    return;

  const auto &look = GetLook();

  using Style = LiteTileRenderer::Style;

  /* the "-" and "+" buttons first, so they are drawn on the card */
  Button &minus =
    AddButton(std::make_unique<LiteTileRenderer>(look.heading1_font,
                                                 "\xe2\x88\x92",
                                                 LiteIcon::NONE, COLOR_TEXT,
                                                 Style::SOFT, true),
              [this, decrease]{ decrease(); Refresh(); });
  Button &plus =
    AddButton(std::make_unique<LiteTileRenderer>(look.heading1_font, "+",
                                                 LiteIcon::NONE, COLOR_WHITE,
                                                 Style::PRIMARY, true),
              [this, increase]{ increase(); Refresh(); });

  auto content = [text, value](LiteRow &row){
    row.title = text;
    value(row);
    UseLanguageDecimalSeparator(row.value.buffer());
  };

  const unsigned margin = 2 * GetStepperButtonWidth() +
    Layout::GetTextPadding();
  Button &card =
    AddButton(std::make_unique<LiteRowRenderer>(look.small_font,
                                                look.small_font,
                                                look.heading1_font,
                                                std::move(content), margin),
              nullptr, false);
  rows.push_back({&card, &minus, &plus});
}

void
LitePage::LayoutRows() noexcept
{
  const PixelRect rc = client_area.GetClientRect();
  const int margin = Layout::Scale(8);
  const int left = rc.left + margin, right = rc.right - margin;

  /* the back button and the title */
  const unsigned header_height = std::max(Layout::Scale(44u),
                                          Layout::GetMinimumControlHeight());
  const int header_top = rc.top + margin;
  const int header_bottom = header_top + int(header_height);
  buttons.front().Move({left, header_top,
                        left + int(header_height), header_bottom});
  title.Move({left + int(header_height) + 2 * margin, header_top,
              right, header_bottom});

  if (rows.empty())
    return;

  /* the rows, as high as the prototype's cards where they fit */
  const int top = header_bottom + margin;
  const unsigned available = std::max(rc.bottom - margin - top, 1);
  const unsigned row_height =
    std::min(std::max(Layout::Scale(46u), Layout::GetMinimumControlHeight()),
             available / unsigned(rows.size()));

  const unsigned button_width = GetStepperButtonWidth();
  const int button_gap = Layout::Scale(3);

  int y = top;
  for (auto &row : rows) {
    const int bottom = y + int(row_height);
    row.card->Move({left, y, right, bottom});

    if (row.plus != nullptr) {
      const int plus_left = right - button_gap - int(button_width);
      const int minus_left = plus_left - int(button_width);
      row.plus->Move({plus_left, y + button_gap,
                      plus_left + int(button_width), bottom - button_gap});
      row.minus->Move({minus_left, y + button_gap,
                       plus_left, bottom - button_gap});
    }

    y = bottom;
  }
}

} // anonymous namespace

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

  page.AddSwitch(C_("Lite menu", "Waypoint names"),
                 C_("Lite menu", "Landables and task"),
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
    row.title = C_("Lite menu", "All map settings");
    row.detail = C_("Lite menu", "Configuration");
    row.trailing = LiteRow::Trailing::CHEVRON;
  }, []{ InputEvents::eventSetup("System"); });

  page.Run();
}

static const GlidePolar &
GetGlidePolar() noexcept
{
  return CommonInterface::GetComputerSettings().polar.glide_polar_task;
}

void
ShowLiteGliderPage() noexcept
{
  LitePage page(C_("Lite menu", "Glider"));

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
  }, []{ InputEvents::eventSetup("Plane"); });

  if (GetGlidePolar().IsBallastable())
    page.AddStepper(C_("Lite menu", "Ballast"),
                    [](LiteRow &row){
                      row.value.Format("%.0f L",
                                       GetGlidePolar().GetBallastLitres());
                    },
                    []{
                      const double l = GetGlidePolar().GetBallastLitres();
                      ActionInterface::SetBallastLitres(std::max(l - 10, 0.));
                    },
                    []{
                      const auto &polar = GetGlidePolar();
                      double max = polar.GetMaxBallast();
                      if (max < 10)
                        max = 400;
                      ActionInterface::SetBallastLitres(
                        std::min(polar.GetBallastLitres() + 10, max));
                    });

  /* bugs as the loss of performance: 0 % is a clean glider */
  page.AddStepper(C_("Lite menu", "Bugs"),
                  [](LiteRow &row){
                    const double bugs =
                      CommonInterface::GetComputerSettings().polar.bugs;
                    row.value.Format("%.0f %%", (1 - bugs) * 100);
                  },
                  []{
                    const double bugs =
                      CommonInterface::GetComputerSettings().polar.bugs;
                    ActionInterface::SetBugs(std::min(bugs + 0.05, 1.));
                  },
                  []{
                    const double bugs =
                      CommonInterface::GetComputerSettings().polar.bugs;
                    ActionInterface::SetBugs(std::max(bugs - 0.05, 0.5));
                  });

  page.AddStepper(C_("Lite menu", "Crew"),
                  [](LiteRow &row){
                    FormatUserMass(GetGlidePolar().GetCrewMass(),
                                   row.value.buffer());
                  },
                  []{
                    const double crew = GetGlidePolar().GetCrewMass();
                    ActionInterface::SetCrewMass(std::max(crew - 5, 0.));
                  },
                  []{
                    const double crew = GetGlidePolar().GetCrewMass();
                    ActionInterface::SetCrewMass(std::min(crew + 5, 300.));
                  });

  page.AddStepper("QNH",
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

  page.AddStepper(C_("Lite menu", "MacCready"),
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

  page.Run();
}
