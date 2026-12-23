// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "MenuBar.hpp"
#include "ui/window/ContainerWindow.hpp"
#include "ui/window/SingleWindow.hpp"
#include "Input/InputEvents.hpp"
#include "Screen/Layout.hpp"
#include "Look/ButtonLook.hpp"
#include "Look/Colors.hpp"
#include "Renderer/MenuTileRenderer.hpp"

#include <algorithm>
#include <cassert>

unsigned
MenuBar::GetButtonHeight(unsigned screen_height, bool portrait) noexcept
{
  unsigned height = std::max(1u,
    screen_height / (portrait ? menubar_height_scale_factor : 5u));
  const unsigned cap = Layout::GetInflightButtonHeight();
  if (portrait && cap > 0 && height > cap)
    height = cap;
  return height;
}

[[gnu::pure]]
static PixelRect
GetButtonPosition(unsigned i, PixelRect rc)
{
  const unsigned screen_width = rc.GetWidth();
  const unsigned screen_height = rc.GetHeight();
  const bool portrait = screen_height > screen_width;

  unsigned width = std::max(1u, screen_width / (portrait ? 4u : 5u));
  unsigned height = MenuBar::GetButtonHeight(screen_height, portrait);

  if (i >= 10) {
    /* XCSoar Lite: a grid of 3 x 3 at the thumb, and one corner far
       from it */
    const PixelRect all = rc;
    width = std::max(1u, screen_width / (portrait ? 3u : 4u));
    if (portrait)
      /* the same proportions on every screen: the height for the
         classic buttons is limited by the resolution, and would
         flatten the tiles of a large or a square window */
      height = std::clamp(width * 9 / 10, height,
                          std::max(height, screen_height / 4));
    else {
      height = std::max(1u, screen_height / 4);
      /* on a nearly square map, a quarter is too narrow for the
         labels */
      width = std::max(width, std::min(screen_width / 3, height * 5 / 4));
    }

    if (i < 19) {
      rc.left = all.right - int((3 - (i - 10) % 3) * width);
      rc.top = all.bottom - int((3 - (i - 10) / 3) * height);
    }
  } else if (i == 0) {
    rc.left = rc.right;
    rc.top = rc.bottom;
  } else if (i < 5) {
    if (portrait) {
      rc.left += width * (i - 1);
      rc.top = rc.bottom - height;
    } else
      rc.top += height * (i - 1);
  } else {
    if (portrait)
      width = std::max(1u, screen_width / 3);

    rc.left = rc.right - width;
    rc.top += (i - 5) * height;
  }

  rc.right = rc.left + width;
  rc.bottom = rc.top + height;
  return rc;
}

bool
MenuBar::Button::OnClicked() noexcept
{
  if (event > 0)
    InputEvents::ProcessEvent(event);
  return true;
}

MenuBar::MenuBar(ContainerWindow &parent, const PixelRect &rc,
                 const ButtonLook &_look)
  :look(_look)
{
  WindowStyle style;
  style.Hide();
  style.Border();

  for (unsigned i = 0; i < MAX_BUTTONS; ++i) {
    PixelRect button_rc = GetButtonPosition(i, rc);
    buttons[i].Create(parent, look, "", button_rc, style);
  }
}

void
MenuBar::ShowButton(unsigned i, bool enabled, const char *text,
                    unsigned event, LiteIcon icon)
{
  assert(i < MAX_BUTTONS);

  Button &button = buttons[i];

  if (icon != LiteIcon::NONE) {
    /* what a pilot looks for in flight stands out */
    const Color color = i >= 17 ? COLOR_TEXT_SECONDARY : COLOR_XCSOAR;
    button.SetRenderer(std::make_unique<MenuTileRenderer>(*look.font, text,
                                                          icon, color));
  } else
    button.SetMenuCaption(look, text);
  button.SetEnabled(enabled && event > 0);
  button.SetEvent(event);
  button.ShowOnTop();
}

void
MenuBar::HideButton(unsigned i)
{
  assert(i < MAX_BUTTONS);

  buttons[i].Hide();
}

void
MenuBar::OnResize(const PixelRect &rc)
{
  for (unsigned i = 0; i < MAX_BUTTONS; ++i)
    buttons[i].Move(GetButtonPosition(i, rc));
}

void
MenuBar::BringToTop(UI::SingleWindow &parent) noexcept
{
  for (auto &button : buttons)
    if (button.IsVisible())
      parent.BringToTopBelowDialogs(button);
}

PixelRect
MenuBar::GetRemainingRectAboveBottomButtons(PixelRect rc) const noexcept
{
  const int bottom = rc.bottom;

  for (const auto &button : buttons) {
    if (!button.IsVisible())
      continue;

    const PixelRect button_rc = button.GetPosition();
    if (button_rc.top < bottom && button_rc.bottom >= bottom)
      rc.bottom = std::min(rc.bottom, button_rc.top);
  }

  return rc;
}
