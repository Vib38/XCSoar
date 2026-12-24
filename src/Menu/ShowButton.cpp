// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "ShowButton.hpp"
#include "Renderer/ButtonRenderer.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Renderer/CompassRenderer.hpp"
#include "Look/ButtonLook.hpp"
#include "Look/Colors.hpp"
#include "Language/Language.hpp"
#include "Look/DialogLook.hpp"
#include "UIGlobals.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Canvas.hpp"
#include "Asset.hpp"
#include "ui/dim/Rect.hpp"
#include "Input/InputEvents.hpp"
#include "PageActions.hpp"

#include <memory>

#ifdef ANDROID
#include "Hardware/RotateDisplay.hpp"
#include "DisplayOrientation.hpp"
#include "Android/Main.hpp"
#include "Android/NativeView.hpp"
#include "Renderer/BitmapButtonRenderer.hpp"
#include "java/Global.hxx"
#endif

/**
 * Map overlay buttons (menu, zoom) are hidden on special
 * pages; see PageActions::AllowMapOverlayButtons().
 */
class ShowMapOverlayButtonRenderer : public ButtonRenderer {
  std::unique_ptr<ButtonRenderer> inner;

public:
  explicit ShowMapOverlayButtonRenderer(std::unique_ptr<ButtonRenderer> _inner) noexcept
    :inner(std::move(_inner)) {}

  unsigned GetMinimumButtonWidth() const noexcept override {
    return inner->GetMinimumButtonWidth();
  }

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override {
    if (!PageActions::AllowMapOverlayButtons())
      return;

    inner->DrawButton(canvas, rc, state);
  }
};

/**
 * A map button of XCSoar Lite: a small white badge like the
 * compass, in the corner of a larger touch area.
 */
class LiteMenuBadgeRenderer final : public ButtonRenderer {
  const LiteIcon icon;

public:
  explicit LiteMenuBadgeRenderer(LiteIcon _icon) noexcept:icon(_icon) {}

  unsigned GetMinimumButtonWidth() const noexcept override {
    return Layout::GetMaximumControlHeight();
  }

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override {
    const int inset = CompassRenderer::GetCenterInset();
    const PixelPoint center{rc.right - inset, rc.bottom - inset};
    const bool pressed = state == ButtonState::PRESSED;
    const Color dark = HasColors() ? COLOR_TEXT : COLOR_BLACK;

    const auto Badge = [&](int radius, Color color) {
      FillLiteRoundRect(canvas,
                        {center.x - radius, center.y - radius,
                         center.x + radius, center.y + radius},
                        radius, color);
    };

    const int radius = Layout::Scale(14);
    Badge(radius + int(std::max(Layout::ScaleFinePenWidth(1), 1u)),
          HasColors() ? Color(0xcb, 0xd5, 0xe1) : COLOR_BLACK);
    Badge(radius, pressed ? dark : COLOR_WHITE);
    /* the signs of the zoom buttons fill less of their grid */
    DrawLiteIcon(canvas, icon, center,
                 Layout::Scale(icon == LiteIcon::MENU ? 15 : 20),
                 pressed ? COLOR_WHITE : dark);
  }
};

void
ShowMenuButton::Create(ContainerWindow &parent,
                            [[maybe_unused]] const ButtonLook &look,
                            const PixelRect &rc,
                            WindowStyle style) noexcept
{
  Button::Create(parent, rc, style,
                 std::make_unique<ShowMapOverlayButtonRenderer>(
                   std::make_unique<LiteMenuBadgeRenderer>(LiteIcon::MENU)));
}

/**
 * A small white capsule like the other map buttons.  Its word and its
 * colour tell that the map does not follow the aircraft.
 */
class RecentreRenderer final : public ButtonRenderer {
  const ButtonLook &look;

public:
  explicit RecentreRenderer(const ButtonLook &_look) noexcept:look(_look) {}

  unsigned GetMinimumButtonWidth() const noexcept override {
    return ShowRecentreButton::GetSize(look).width;
  }

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override {
    const bool pressed = state == ButtonState::PRESSED;
    const int border = std::max(Layout::ScaleFinePenWidth(1), 1u);
    const int radius = Layout::Scale(11);
    const Color color = !HasColors() ? COLOR_BLACK : COLOR_XCSOAR;
    const Color fill = pressed ? color : COLOR_WHITE;
    const Color text = pressed ? COLOR_WHITE : color;

    const PixelPoint center = rc.GetCenter();
    PixelRect capsule{rc.left + border, center.y - radius,
                      rc.right - border, center.y + radius};
    PixelRect outer = capsule;
    outer.Grow(border);
    FillLiteRoundRect(canvas, outer, radius + border,
                      HasColors() ? COLOR_BUTTON_BORDER : COLOR_BLACK);
    FillLiteRoundRect(canvas, capsule, radius, fill);

    const int icon = Layout::Scale(13);
    int x = capsule.left + Layout::Scale(8);
    DrawLiteIcon(canvas, LiteIcon::LOCATE, {x + icon / 2, center.y}, icon,
                 text);
    x += icon + Layout::Scale(4);

    const Font &font = UIGlobals::GetDialogLook().small_font_bold;
    canvas.Select(font);
    canvas.SetBackgroundTransparent();
    canvas.SetTextColor(text);
    canvas.DrawText({x, center.y - int(font.GetHeight()) / 2},
                    _("Recentre"));
  }
};

PixelSize
ShowRecentreButton::GetSize(const ButtonLook &) noexcept
{
  const Font &font = UIGlobals::GetDialogLook().small_font_bold;
  return {font.TextSize(_("Recentre")).width + Layout::Scale(36u),
          std::max(Layout::GetMaximumControlHeight(), Layout::Scale(32u))};
}

void
ShowRecentreButton::Create(ContainerWindow &parent, const ButtonLook &look,
                           const PixelRect &rc, WindowStyle style) noexcept
{
  Button::Create(parent, rc, style,
                 std::make_unique<ShowMapOverlayButtonRenderer>(
                   std::make_unique<RecentreRenderer>(look)));
}

/**
 * What the "PEV" button says.
 *
 * @param measure write zeroes for all digits, to keep the button from
 * wobbling while it counts
 */
static StaticString<48>
FormatPilotEvent(const PilotEventStatus &status, bool measure) noexcept
{
  using State = PilotEventStatus::State;

  StaticString<16> countdown;
  countdown.Format("%u:%02u", status.seconds / 60, status.seconds % 60);
  if (measure)
    for (char *p = countdown.buffer(); *p != 0; ++p)
      if (*p >= '0' && *p <= '9')
        *p = '0';

  StaticString<48> text;
  switch (status.state) {
  case State::UNUSED:
  case State::READY:
    text = _("PEV");
    break;

  case State::WAITING:
    text.Format(_("Opens in %s"), countdown.c_str());
    break;

  case State::OPEN:
    if (status.has_countdown)
      text.Format(C_("Start window", "Open %s"), countdown.c_str());
    else
      text = _("Start open");
    break;
  }

  return text;
}

/**
 * A white capsule like the other map buttons; green while the start
 * is open.
 */
class PilotEventRenderer final : public ButtonRenderer {
  const ShowPilotEventButton &button;

public:
  explicit PilotEventRenderer(const ShowPilotEventButton &_button) noexcept
    :button(_button) {}

  unsigned GetMinimumButtonWidth() const noexcept override {
    return button.GetSize().width;
  }

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override {
    using State = PilotEventStatus::State;

    const PilotEventStatus &status = button.GetStatus();
    const bool pressed = state == ButtonState::PRESSED;
    const bool open = status.state == State::OPEN;
    const int border = std::max(Layout::ScaleFinePenWidth(1), 1u);
    const int radius = Layout::Scale(14);

    /* the colours of the "Start open" InfoBox: blue, then green */
    const Color color = !HasColors() ? COLOR_BLACK
      : open ? Color(0x15, 0x80, 0x3d)
      : status.state == State::WAITING ? Color(0x1d, 0x4e, 0xd8)
      : COLOR_TEXT;
    const bool filled = pressed != open;
    const Color fill = filled ? color : COLOR_WHITE;
    const Color text_color = filled ? COLOR_WHITE : color;

    /* as far from the edge as the round buttons on the other side */
    const int margin = CompassRenderer::GetCenterInset() - radius;
    const int y = rc.GetCenter().y;
    const PixelRect capsule{rc.left + margin, y - radius,
                            rc.right - margin, y + radius};
    PixelRect outer = capsule;
    outer.Grow(border);
    FillLiteRoundRect(canvas, outer, radius + border,
                      HasColors() ? COLOR_BUTTON_BORDER : COLOR_BLACK);
    FillLiteRoundRect(canvas, capsule, radius, fill);

    const int icon = Layout::Scale(15);
    int x = capsule.left + Layout::Scale(9);
    DrawLiteIcon(canvas, LiteIcon::CLOCK, {x + icon / 2, y}, icon,
                 text_color);
    x += icon + Layout::Scale(5);

    const Font &font = *UIGlobals::GetDialogLook().button.font;
    canvas.Select(font);
    canvas.SetBackgroundTransparent();
    canvas.SetTextColor(text_color);
    canvas.DrawText({x, y - int(font.GetHeight()) / 2},
                    FormatPilotEvent(status, false).c_str());
  }
};

PixelSize
ShowPilotEventButton::GetSize() const noexcept
{
  const Font &font = *UIGlobals::GetDialogLook().button.font;
  const unsigned margin = CompassRenderer::GetCenterInset() - Layout::Scale(14);
  return {font.TextSize(FormatPilotEvent(status, true).c_str()).width +
          Layout::Scale(9u + 15u + 5u + 11u) + 2 * margin,
          std::max(Layout::GetMaximumControlHeight(), Layout::Scale(32u))};
}

void
ShowPilotEventButton::Create(ContainerWindow &parent, const PixelRect &rc,
                             WindowStyle style) noexcept
{
  Button::Create(parent, rc, style,
                 std::make_unique<ShowMapOverlayButtonRenderer>(
                   std::make_unique<PilotEventRenderer>(*this)));
}

bool
ShowPilotEventButton::OnClicked() noexcept
{
  AnnouncePilotEvent();
  return true;
}

bool
ShowRecentreButton::OnClicked() noexcept
{
  InputEvents::eventPan("off");
  return true;
}

bool
ShowMenuButton::OnClicked() noexcept
{
  InputEvents::ShowMenu();
  return true;
}

void
ShowZoomButton::Create(ContainerWindow &parent,
                       [[maybe_unused]] const ButtonLook &look,
                       const PixelRect &rc, Sign _sign,
                       WindowStyle style) noexcept
{
  sign = _sign;
  Button::Create(parent, rc, style,
                 std::make_unique<ShowMapOverlayButtonRenderer>(
                   std::make_unique<LiteMenuBadgeRenderer>(sign == Sign::ZOOM_IN
                                                           ? LiteIcon::PLUS
                                                           : LiteIcon::MINUS)));
}

bool
ShowZoomButton::OnClicked() noexcept
{
  InputEvents::eventZoom(sign == Sign::ZOOM_IN ? "in" : "out");
  return true;
}

#ifdef ANDROID

#include "Resources.hpp"

void
ShowRotateButton::Create(ContainerWindow &parent, const PixelRect &rc,
                         WindowStyle style) noexcept
{
  bitmap.Load(IDB_ROTATE);
  Button::Create(parent, rc, style,
                 std::make_unique<BitmapButtonRenderer>(bitmap, true));
}

bool
ShowRotateButton::OnClicked() noexcept
{
  /* query the device sensor for the current physical orientation
     and rotate to it */
  if (native_view != nullptr) {
    auto orientation = static_cast<DisplayOrientation>(
      native_view->GetPhysicalOrientation(Java::GetEnv()));
    if (orientation != DisplayOrientation::DEFAULT)
      Display::Rotate(orientation);
  }

  /* hide the button immediately */
  Hide();

  return true;
}

#endif /* ANDROID */

bool
HasRoomForZoomButtons(unsigned map_height, unsigned button_height) noexcept
{
  return map_height >= CompassRenderer::GetSlotHeight() + 3 * button_height;
}
