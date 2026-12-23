// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "ShowButton.hpp"
#include "Renderer/ButtonRenderer.hpp"
#include "Renderer/SymbolButtonRenderer.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Renderer/CompassRenderer.hpp"
#include "Look/ButtonLook.hpp"
#include "Look/Colors.hpp"
#include "Screen/Layout.hpp"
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

static std::unique_ptr<ButtonRenderer>
MakeMapOverlaySymbolButton(const ButtonLook &look,
                           const char *caption) noexcept
{
  return std::make_unique<ShowMapOverlayButtonRenderer>(
    std::make_unique<SymbolButtonRenderer>(look, caption));
}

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
    DrawLiteIcon(canvas, icon, center, Layout::Scale(15),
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

void
ShowPanButton::Create(ContainerWindow &parent, const PixelRect &rc,
                      WindowStyle style) noexcept
{
  Button::Create(parent, rc, style,
                 std::make_unique<ShowMapOverlayButtonRenderer>(
                   std::make_unique<LiteMenuBadgeRenderer>(LiteIcon::LOUPE)));
}

bool
ShowPanButton::OnClicked() noexcept
{
  InputEvents::eventPan("on");
  return true;
}

bool
ShowMenuButton::OnClicked() noexcept
{
  InputEvents::ShowMenu();
  return true;
}

void
ShowZoomButton::Create(ContainerWindow &parent, const ButtonLook &look,
                       const PixelRect &rc, Sign _sign,
                       WindowStyle style) noexcept
{
  sign = _sign;
  Button::Create(parent, rc, style,
                 MakeMapOverlaySymbolButton(look,
                                          sign == Sign::ZOOM_IN ? "+" : "-"));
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
