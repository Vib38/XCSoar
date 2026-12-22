// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "ButtonRenderer.hpp"
#include "LiteTileRenderer.hpp"
#include "ui/canvas/Color.hpp"
#include "util/StaticString.hxx"

class Font;

/**
 * A tile of the XCSoar Lite menu on the map: an icon above a label.
 */
class MenuTileRenderer final : public ButtonRenderer {
  const Font &font;
  const StaticString<64> caption;
  const LiteIcon icon;
  const Color icon_color;

public:
  MenuTileRenderer(const Font &_font, const char *_caption,
                   LiteIcon _icon, Color _icon_color) noexcept
    :font(_font), caption(_caption), icon(_icon),
     icon_color(_icon_color) {}

  [[gnu::pure]]
  unsigned GetMinimumButtonWidth() const noexcept override;

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override;
};
