// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "AirspaceWarningMonitor.hpp"
#include "time/PeriodClock.hpp"
#include "CurrentAirspacesWidget.hpp"
#include "Interface.hpp"
#include "Asset.hpp"
#include "Audio/Sound.hpp"
#include "Form/Button.hpp"
#include "Dialogs/Airspace/Airspace.hpp"
#include "Dialogs/Airspace/AirspaceWarningDialog.hpp"
#include "ui/event/Idle.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "UIGlobals.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/AnyCanvas.hpp"
#include "ui/canvas/Font.hpp"
#include "Widget/WindowWidget.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/event/KeyCode.hpp"
#include "ui/window/ContainerWindow.hpp"
#include "Language/Language.hpp"
#include "Engine/Airspace/AirspaceWarning.hpp"
#include "Engine/Airspace/AirspaceWarningManager.hpp"
#include "Engine/Airspace/AbstractAirspace.hpp"
#include "Engine/Airspace/AirspaceWarningConfig.hpp"
#include "Airspace/ProtectedAirspaceWarningManager.hpp"
#include "Airspace/SpokenAlert.hpp"
#include "Formatter/AirspaceFormatter.hpp"
#include "Formatter/TimeFormatter.hpp"
#include "Formatter/UserUnits.hpp"
#include "util/StaticString.hxx"
#include "Components.hpp"
#include "BackendComponents.hpp"
#include "LogFile.hpp"
#include "MainWindow.hpp"
#include "Message.hpp"

#include <boost/container/static_vector.hpp>

#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <algorithm>

#include <array>
#include <string>
#include <cstring>

/**
 * The alert at the bottom of the map: a coloured header that says what
 * happens and where, and one tile for each answer.
 */
class AirspaceAlertWindow final : public ContainerWindow {
public:
  static constexpr std::size_t MAX_BUTTONS = 4;

  /** what happens, e.g. "Entry in 45 sec, 1.2 km" */
  StaticString<96> status;

  /** the name of the airspace */
  StaticString<128> name;

  /** altitudes, frequency and class */
  StaticString<160> details;

  bool inside = false;

private:
  boost::container::static_vector<Button, MAX_BUTTONS> buttons;

public:
  void AddButton(const char *caption, LiteIcon icon, Color icon_color,
                 LiteTileRenderer::Style style,
                 std::function<void()> callback) noexcept {
    WindowStyle button_style;
    button_style.TabStop();

    buttons.emplace_back(*this, PixelRect{0, 0, 1, 1}, button_style,
                         std::make_unique<LiteTileRenderer>(
                           UIGlobals::GetDialogLook().bold_font, caption,
                           icon, icon_color, style),
                         std::move(callback));
  }

  /** How high does this window need to be with the given width? */
  [[gnu::pure]]
  unsigned GetHeight(unsigned width) const noexcept {
    return GetHeaderHeight() + 2 * GetMargin() +
      GetRows(width) * GetTileHeight();
  }

private:
  static unsigned GetMargin() noexcept {
    return Layout::Scale(3u);
  }

  static unsigned GetTileHeight() noexcept {
    return std::max(Layout::Scale(48u), Layout::GetMaximumControlHeight());
  }

  static unsigned GetHeaderHeight() noexcept {
    const auto &look = UIGlobals::GetDialogLook();
    return 2 * look.small_font.GetHeight() + look.bold_font.GetHeight() +
      Layout::Scale(12u);
  }

  /** All tiles in one row if they fit, otherwise two in each row. */
  [[gnu::pure]]
  unsigned GetColumns(unsigned width) const noexcept {
    const unsigned n = buttons.size();
    return width >= n * Layout::Scale(115u) ? n : 2;
  }

  [[gnu::pure]]
  unsigned GetRows(unsigned width) const noexcept {
    const unsigned columns = GetColumns(width);
    return (buttons.size() + columns - 1) / columns;
  }

protected:
  void OnResize(PixelSize new_size) noexcept override {
    ContainerWindow::OnResize(new_size);

    if (buttons.empty())
      return;

    const int margin = GetMargin();
    const unsigned n = buttons.size();
    const unsigned columns = GetColumns(new_size.width);
    const unsigned rows = GetRows(new_size.width);
    const int width = std::max(int(new_size.width) - 2 * margin, 1);
    const int tile_height = GetTileHeight();

    /* with an odd number of tiles the first one, the main action, has a
       row of its own */
    unsigned i = 0;
    int y = int(GetHeaderHeight()) + margin;
    for (unsigned row = 0; row < rows; ++row, y += tile_height) {
      const unsigned in_row = row == 0
        ? n - (rows - 1) * columns
        : columns;
      for (unsigned column = 0; column < in_row; ++column, ++i)
        buttons[i].Move({
            margin + width * int(column) / int(in_row), y,
            margin + width * int(column + 1) / int(in_row),
            y + tile_height});
    }

    Invalidate();
  }

  void OnPaint(Canvas &canvas) noexcept override {
    const auto &look = UIGlobals::GetDialogLook();
    const bool colours = HasColors();

    canvas.Clear(look.background_color);

    PixelRect header = GetClientRect();
    header.bottom = int(GetHeaderHeight());

    /* white on the dark red is 6.5:1, slate on the amber 10:1; without
       colours, plain text has more contrast than a dithered fill */
    const Color background = !colours
      ? COLOR_WHITE
      : (inside ? Color(0xb9, 0x1c, 0x1c) : Color(0xfa, 0xcc, 0x15));
    const Color text = !colours
      ? COLOR_BLACK
      : (inside ? COLOR_WHITE : COLOR_TEXT);

    canvas.DrawFilledRectangle(header, background);
    canvas.SetTextColor(text);
    canvas.SetBackgroundTransparent();

    /* a warning sign, as high as the text */
    const int padding = Layout::Scale(8);
    const unsigned icon_size = header.GetHeight() * 3 / 5;
    const PixelPoint icon_center{
      header.left + padding + int(icon_size) / 2, header.GetCenter().y,
    };
    DrawLiteIcon(canvas, LiteIcon::TRAFFIC, icon_center, icon_size, text);
    canvas.Select(look.bold_font);
    const PixelSize mark = canvas.CalcTextSize("!");
    canvas.DrawText({icon_center.x - int(mark.width) / 2,
                     icon_center.y + int(icon_size) / 8 -
                     int(mark.height) / 2}, "!");
    canvas.Select(look.small_font_bold);

    const int x = icon_center.x + int(icon_size) / 2 + padding;
    const unsigned width = std::max(header.right - padding - x, 1);
    int y = header.top + Layout::Scale(6);

    canvas.DrawClippedText({x, y}, width, status);
    y += int(look.small_font.GetHeight());
    canvas.Select(look.bold_font);
    canvas.DrawClippedText({x, y}, width, name);
    y += int(look.bold_font.GetHeight());
    canvas.Select(look.small_font);
    /* without room for all, leave out the last part rather than cut a
       word */
    StaticString<256> line(details);
    while (canvas.CalcTextWidth(line) > width) {
      char *const dot = strrchr(line.buffer(), '\xc2');
      if (dot == nullptr || dot == line.buffer())
        break;
      *dot = '\0';
    }
    canvas.DrawClippedText({x, y}, width, line);

    ContainerWindow::OnPaint(canvas);
  }
};

/** when did the previous alert make room for another one? */
static PeriodClock last_change_clock;

class AirspaceWarningWidget final
  : public WindowWidget {

  AirspaceWarningMonitor &monitor;
  ProtectedAirspaceWarningManager &manager;

  const ConstAirspacePtr airspace;
  AirspaceWarning::State state;
  AirspaceInterceptSolution solution;

  /** the width given by the last layout, for GetMinimumSize() */
  unsigned width = 0;

  AirspaceAlertWindow &GetAlert() noexcept {
    return static_cast<AirspaceAlertWindow &>(GetWindow());
  }

  const AirspaceAlertWindow &GetAlert() const noexcept {
    return static_cast<const AirspaceAlertWindow &>(GetWindow());
  }

  /** Write the current state into the header. */
  void UpdateText() noexcept {
    auto &w = GetAlert();
    w.inside = state == AirspaceWarning::WARNING_INSIDE;
    w.name.clear();
    /* some files have double spaces in their names */
    for (const char *p = airspace->GetName(); *p != 0; ++p)
      if (*p != ' ' || p[1] != ' ')
        w.name.push_back(*p);

    if (w.inside)
      w.status = _("You are inside this airspace");
    else if (solution.IsValid() &&
             solution.elapsed_time < std::chrono::seconds{1})
      w.status = _("Entering this airspace now");
    else {
      w.status.Format(_("Entry in %s"),
                      FormatTimespanSmart(solution.elapsed_time,
                                          2).c_str());

      if (solution.distance > 0)
        w.status.AppendFormat(" \xc2\xb7 %s",
                              FormatUserDistanceSmart(solution.distance)
                              .c_str());
      else if (solution.IsValid()) {
        /* the airspace is right above or below us, so the intercept has
           no horizontal distance: show the vertical one instead */
        char relative_altitude[32];
        FormatRelativeUserAltitude(solution.altitude
                                   - CommonInterface::Basic().nav_altitude,
                                   relative_altitude);
        w.status.AppendFormat(" \xc2\xb7 %s", relative_altitude);
      }
    }

    char base[32], top[32];
    AirspaceFormatter::FormatAltitudeShort(base, airspace->GetBase());
    AirspaceFormatter::FormatAltitudeShort(top, airspace->GetTop());
    /* what matters most comes first: a long line is cut off */
    w.details.Format("%s \xe2\x80\x93 %s", base, top);

    if (const auto frequency = airspace->GetRadioFrequency();
        frequency.IsDefined()) {
      char buffer[16];
      if (frequency.Format(buffer, std::size(buffer)) != nullptr)
        w.details.AppendFormat(" \xc2\xb7 %s", buffer);
    }

    w.details.AppendFormat(" \xc2\xb7 %s",
                           gettext(AirspaceFormatter::
                                   GetClassOrType(*airspace)));

    w.Invalidate();
  }

  /** The alert is answered: remove it and look for the next one. */
  void Close() noexcept {
    last_change_clock.Update();
    monitor.Schedule();
    CommonInterface::main_window->SetBottomBannerWidget(nullptr);
  }

  /**
   * Was this tap meant for the previous alert at the same place (e.g.
   * the second tap of a double tap)?  The pilot had no time to read
   * this one.
   */
  static bool IsRepeatedTap() noexcept {
    return last_change_clock.IsDefined() &&
      !last_change_clock.Check(std::chrono::milliseconds{800});
  }

  void Acknowledge() noexcept {
    if (IsRepeatedTap())
      return;

    try {
      if (state == AirspaceWarning::WARNING_INSIDE)
        manager.AcknowledgeInside(airspace);
      else
        manager.AcknowledgeWarning(airspace);
    } catch (...) {
      LogError(std::current_exception(),
               "Failed to acknowledge airspace warning");
      Message::AddMessage(_("Failed to acknowledge airspace warning"));
      return;
    }

    Close();
  }

  void AcknowledgeDay() noexcept {
    if (IsRepeatedTap())
      return;

    try {
      manager.AcknowledgeDay(airspace);
    } catch (...) {
      LogError(std::current_exception(),
               "Failed to acknowledge airspace warning for day");
      Message::AddMessage(_("Failed to acknowledge airspace warning for day"));
      return;
    }

    Close();
  }

  void AddButtons() noexcept {
    using Style = LiteTileRenderer::Style;
    auto &w = GetAlert();

    /* say how long the alert stays quiet: it is a setting */
    const auto &config =
      CommonInterface::GetComputerSettings().airspace.warnings;
    StaticString<64> remind;
    remind.Format(_("Remind me in %s"),
                  FormatTimespanSmart(std::chrono::seconds{config.acknowledgement_time},
                                      2).c_str());

    if (char *space = strrchr(remind.buffer(), ' ')) {
      /* no line break between the number and its unit */
      const std::string unit{space + 1};
      *space = '\0';
      remind.append("\xc2\xa0");
      remind.append(unit.c_str());
    }

    w.AddButton(remind, LiteIcon::CLOCK, COLOR_WHITE, Style::PRIMARY,
                [this]{ Acknowledge(); });

    w.AddButton(_("No more alerts today"), LiteIcon::BELL_OFF,
                Color(0xb4, 0x53, 0x09), Style::LIGHT,
                [this]{ AcknowledgeDay(); });

    /* granting a clearance also silences every other airspace at the
       same place, so it is not offered here, but behind "Details" */
    w.AddButton(_("Details"), LiteIcon::INFO,
                COLOR_TEXT_SECONDARY, Style::LIGHT,
                [this]{
                  /* the list shows the same airspace, and on a low
                     screen its buttons need the room */
                  auto &main_window = *CommonInterface::main_window;
                  main_window.SetBottomBannerVisible(false);
                  dlgAirspaceWarningsShowModal(manager);
                  /* this object may be gone by now */
                  main_window.SetBottomBannerVisible(true);
                });
  }

public:
  AirspaceWarningWidget(AirspaceWarningMonitor &_monitor,
                        ProtectedAirspaceWarningManager &_manager,
                        ConstAirspacePtr _airspace,
                        AirspaceWarning::State _state,
                        const AirspaceInterceptSolution &_solution) noexcept
    :monitor(_monitor), manager(_manager),
     airspace(std::move(_airspace)), state(_state),
     solution(_solution) {}

  ~AirspaceWarningWidget() noexcept {
    assert(monitor.warning_widget == this);
    monitor.warning_widget = nullptr;
  }

  /* virtual methods from class Widget */

  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override {
    width = rc.GetWidth();

    WindowStyle style;
    style.ControlParent();
    style.Hide();

    auto w = std::make_unique<AirspaceAlertWindow>();
    w->Create(parent, rc, style);
    SetWindow(std::move(w));

    AddButtons();
    UpdateText();
  }

  void Show(const PixelRect &rc) noexcept override {
    width = rc.GetWidth();
    WindowWidget::Show(rc);
  }

  void Move(const PixelRect &rc) noexcept override {
    width = rc.GetWidth();
    WindowWidget::Move(rc);
  }

  PixelSize GetMinimumSize() const noexcept override {
    return {width, IsDefined() ? GetAlert().GetHeight(width) : 0u};
  }

  PixelSize GetMaximumSize() const noexcept override {
    return GetMinimumSize();
  }

  bool HasFocus() const noexcept override {
    return IsDefined() && GetAlert().HasFocus();
  }

  bool KeyPress(unsigned key_code) noexcept override {
    /* cursor navigation only while one of the tiles is focused */
    if (!HasFocus())
      return false;

    switch (key_code) {
    case KEY_LEFT:
    case KEY_UP:
      return GetAlert().FocusPreviousControl();

    case KEY_RIGHT:
    case KEY_DOWN:
      return GetAlert().FocusNextControl();

    default:
      return false;
    }
  }

  const AbstractAirspace &GetAirspace() const noexcept {
    return *airspace;
  }

  bool IsInside() const noexcept {
    return state == AirspaceWarning::WARNING_INSIDE;
  }

  bool Update(const AbstractAirspace &_airspace,
              AirspaceWarning::State _state,
              const AirspaceInterceptSolution &_solution) noexcept {
    if (&_airspace != airspace.get())
      return false;

    state = _state;
    solution = _solution;
    UpdateText();
    return true;
  }
};

void
AirspaceWarningMonitor::Reset() noexcept
{
  sound_timer.Cancel();
  sound_interval_counter = 0;
  const auto &calculated = CommonInterface::Calculated();

  last = calculated.airspace_warnings.latest;
}

/**
 * Which alert shall be shown?  That is the most urgent one, but with
 * two airspaces at about the same distance, the order may change each
 * second: then keep the one that is being shown, or else the pilot
 * could not read it and would answer the wrong one.
 *
 * @param shown the airspace that is being shown, or nullptr
 */
static std::optional<AirspaceWarning>
GetWarningToShow(const ProtectedAirspaceWarningManager &manager,
                 const AbstractAirspace *shown) noexcept
{
  const ProtectedAirspaceWarningManager::Lease lease(manager);

  const AirspaceWarning *top = nullptr, *current = nullptr;
  for (const auto &warning : *lease.operator->()) {
    if (!warning.IsActive())
      continue;

    if (top == nullptr)
      top = &warning;

    if (shown != nullptr && &warning.GetAirspace() == shown)
      current = &warning;
  }

  if (top == nullptr)
    return std::nullopt;

  /* another airspace must be this much closer to take over; less if it
     is imminent */
  const FloatDuration top_time = top->GetSolution().elapsed_time;
  const FloatDuration margin{top_time < std::chrono::seconds{15} ? 15 : 30};

  if (current != nullptr && current != top &&
      current->IsInside() == top->IsInside() &&
      (current->IsInside() ||
       current->GetSolution().elapsed_time <
       top_time + margin))
    return *current;

  return *top;
}

static void
SpeakAirspaceWarning(AirspaceWarning::State state,
                     const AirspaceInterceptSolution &solution) noexcept
{
  const auto clips = SpokenAirspaceAlert::From(
      state, solution, CommonInterface::Basic().nav_altitude).GetClips();
  PlayResources(clips);
}

void
AirspaceWarningMonitor::PlayRepetitiveSound() noexcept
{
  const auto &config = CommonInterface::GetComputerSettings().airspace.warnings;
  if (!config.repetitive_sound || backend_components == nullptr)
    return;
  const auto *manager = backend_components->GetAirspaceWarnings();
  if (manager == nullptr)
    return;
  ProtectedAirspaceWarningManager::Lease lease(*manager);
  FloatDuration closest{1000};
  const AirspaceWarning *top = nullptr;
  for (const auto &warning : *lease.operator->()) {
    if (!warning.IsActive())
      continue;
    if (top == nullptr)
      top = &warning;
    if (warning.IsInside())
      closest = {};
    else
      closest = std::min(closest, warning.GetSolution().elapsed_time);
  }
  if (top == nullptr) {
    sound_interval_counter = 0;
    sound_timer.Cancel();
    return;
  }
  const unsigned interval = ((closest * 3 / config.warning_time) + 1) * 2;
  if (sound_interval_counter >= interval) {
    SpeakAirspaceWarning(top->GetWarningState(), top->GetSolution());
    sound_interval_counter = 1;
  } else
    ++sound_interval_counter;
}

void
AirspaceWarningMonitor::HideWidget() noexcept
{
  if (warning_widget == nullptr && current_widget == nullptr)
    return;

  CommonInterface::main_window->SetBottomBannerWidget(nullptr);
}

void
AirspaceWarningMonitor::Check() noexcept
{
  const auto &calculated = CommonInterface::Calculated();

  if (warning_widget == nullptr && current_widget == nullptr
      && calculated.airspace_warnings.latest == last)
    return;

  /* there's a new airspace warning */

  last = calculated.airspace_warnings.latest;

  auto *airspace_warnings = backend_components->GetAirspaceWarnings();
  if (airspace_warnings == nullptr) {
    HideWidget();
    return;
  }

  if (!HasPointer()) {
    /* "classic" list-only view for devices without touch screen */

    if (dlgAirspaceWarningVisible())
      /* already visible */
      return;

    // un-blank the display, speak the warning
    ResetUserIdle();
    if (const auto spoken = airspace_warnings->GetTopWarning();
        spoken && spoken->IsActive()) {
      SpeakAirspaceWarning(spoken->GetWarningState(),
                           spoken->GetSolution());
#ifdef HAVE_VIBRATOR
      PlayHapticFeedback(HapticFeedbackType::ALARM);
#endif
    }

    if (CommonInterface::GetUISettings().enable_airspace_warning_dialog) {
      sound_interval_counter = 0;
      sound_timer.Schedule(std::chrono::milliseconds(500));
    }

    // show airspace warnings dialog
    if (CommonInterface::GetUISettings().enable_airspace_warning_dialog)
      dlgAirspaceWarningsShowModal(*airspace_warnings, true);
    return;
  }

  const auto w =
    GetWarningToShow(*airspace_warnings,
                     warning_widget != nullptr
                     ? &warning_widget->GetAirspace()
                     : nullptr);

  if (w && w->IsActive()) {
    if (current_widget != nullptr) {
      /* An active warning takes the banner. */
      CommonInterface::main_window->SetBottomBannerWidget(nullptr);
      assert(current_widget == nullptr);
    }

    if (CommonInterface::GetUISettings().enable_airspace_warning_dialog) {
      if (warning_widget != nullptr) {
        const bool was_inside = warning_widget->IsInside();
        if (warning_widget->Update(w->GetAirspace(), w->GetWarningState(),
                                   w->GetSolution())) {
          if (w->IsInside() && !was_inside) {
            /* we have just entered it: that needs to be heard, too */
            ResetUserIdle();
            SpeakAirspaceWarning(w->GetWarningState(), w->GetSolution());
#ifdef HAVE_VIBRATOR
            PlayHapticFeedback(HapticFeedbackType::ALARM);
#endif
          }

          return;
        }

        HideWidget();
        assert(warning_widget == nullptr);

        /* a tap now was meant for the previous one */
        last_change_clock.Update();
      }

      warning_widget = new AirspaceWarningWidget(*this, *airspace_warnings,
                                                 w->GetAirspacePtr(),
                                                 w->GetWarningState(),
                                                 w->GetSolution());
      CommonInterface::main_window->SetBottomBannerWidget(warning_widget);
    }

    // un-blank the display, speak the warning
    ResetUserIdle();
    SpeakAirspaceWarning(w->GetWarningState(), w->GetSolution());
#ifdef HAVE_VIBRATOR
    PlayHapticFeedback(HapticFeedbackType::ALARM);
#endif

    if (CommonInterface::GetUISettings().enable_airspace_warning_dialog) {
      sound_interval_counter = 0;
      sound_timer.Schedule(std::chrono::milliseconds(500));
    }
    return;
  }

  // No active warning — check for suppressed inside warnings

  std::array<CurrentAirspacesWidget::Entry, 2> entries;
  const unsigned n = CurrentAirspacesWidget::CollectEntries(*airspace_warnings,
                                                            entries);

  if (n == 0) {
    HideWidget();
    return;
  }

  if (warning_widget != nullptr) {
    CommonInterface::main_window->SetBottomBannerWidget(nullptr);
    assert(warning_widget == nullptr);
  }

  const std::span<const CurrentAirspacesWidget::Entry> entries_span{
    entries.data(), n};

  if (current_widget != nullptr) {
    if (current_widget->Matches(entries_span))
      return;

    CommonInterface::main_window->SetBottomBannerWidget(nullptr);
    assert(current_widget == nullptr);
  }

  current_widget = new CurrentAirspacesWidget(*this, *airspace_warnings,
                                              entries_span);
  CommonInterface::main_window->SetBottomBannerWidget(current_widget);
}
