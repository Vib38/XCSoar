// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "MenuTileRenderer.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/canvas/Font.hpp"
#include "Look/Colors.hpp"
#include "Screen/Layout.hpp"
#include "Asset.hpp"

#include <algorithm>
#include <array>

unsigned
MenuTileRenderer::GetMinimumButtonWidth() const noexcept
{
  return 2 * Layout::GetTextPadding() + font.TextSize(caption.c_str()).width;
}

void
MenuTileRenderer::DrawButton(Canvas &canvas, const PixelRect &rc,
                             ButtonState state) const noexcept
{
  const bool pressed = state == ButtonState::PRESSED;
  const bool focused = state == ButtonState::FOCUSED;
  const bool disabled = state == ButtonState::DISABLED;
  const bool colors = HasColors() && !IsDithered();

  PixelRect tile = rc;
  tile.Grow(-int(GetLiteTileInset()));

  const unsigned radius = std::min({Layout::Scale(12u),
                                    tile.GetWidth() / 2,
                                    tile.GetHeight() / 2});

  /* the ring sets the tile off the map; blue is the keyboard focus */
  const unsigned ring = std::max(Layout::Scale(focused ? 2u : 1u), 1u);
  PixelRect outer = tile;
  outer.Grow(int(ring));
  FillLiteRoundRect(canvas, outer, radius + ring,
                    !colors ? COLOR_BLACK
                    : focused ? Color(0x25, 0x63, 0xeb)
                    : COLOR_BUTTON_BORDER);
  FillLiteRoundRect(canvas, tile, radius,
                    pressed ? (colors ? COLOR_SEPARATOR : COLOR_LIGHT_GRAY)
                    : COLOR_WHITE);

  const Color text = disabled
    ? (colors ? COLOR_TEXT_SECONDARY : COLOR_GRAY)
    : (colors ? COLOR_TEXT : COLOR_BLACK);
  const Color tint = disabled || !colors ? text : icon_color;

  const unsigned padding = Layout::GetTextPadding();
  const unsigned width = tile.GetWidth() > 2 * padding
    ? tile.GetWidth() - 2 * padding : 1;
  const unsigned line_height = font.GetLineSpacing();

  canvas.Select(font);

  /* two lines at most: the icon needs the rest */
  std::array<StaticString<64>, 2> lines;
  const unsigned height = tile.GetHeight();
  const unsigned max_lines =
    height >= 2 * line_height + 2 * font.GetHeight() + 2 * padding ? 2 : 1;
  const unsigned n_lines =
    LiteTileRenderer::FitCaption(canvas, caption.c_str(), width,
                                 max_lines, lines);
  const unsigned text_height = n_lines * line_height;

  const unsigned room = height > text_height + 3 * padding
    ? height - text_height - 3 * padding : 0;
  const unsigned icon_size = std::min({room, font.GetHeight() * 9 / 4,
                                       width});
  const bool show_icon = icon_size >= font.GetHeight() * 3 / 4;

  const unsigned content = text_height +
    (show_icon ? icon_size + padding : 0);
  int y = tile.top + (int(height) - int(content)) / 2;

  if (show_icon) {
    DrawLiteIcon(canvas, icon,
                 {tile.GetCenter().x, y + int(icon_size) / 2},
                 icon_size, tint);
    y += int(icon_size + padding);
  }

  canvas.SetTextColor(text);
  canvas.SetBackgroundTransparent();
  for (unsigned i = 0; i < n_lines; ++i, y += int(line_height))
    canvas.DrawText({tile.GetCenter().x -
                     int(canvas.CalcTextWidth(lines[i])) / 2, y},
                    lines[i]);
}
