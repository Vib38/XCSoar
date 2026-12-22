// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "MenuTileRenderer.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/canvas/Font.hpp"
#include "Look/Colors.hpp"
#include "Screen/Layout.hpp"
#include "Asset.hpp"
#include "Language/Language.hpp"
#include "Look/DialogLook.hpp"
#include "Look/IconLook.hpp"
#include "UIGlobals.hpp"

#include <algorithm>
#include <array>
#include <string_view>

/**
 * Do the lines hold the whole label, broken between words only?
 */
[[gnu::pure]]
static bool
IsComplete(std::string_view label,
           const std::array<StaticString<64>, 2> &lines,
           unsigned n_lines) noexcept
{
  for (unsigned i = 0; i < n_lines; ++i) {
    const std::string_view line{lines[i].c_str()};
    if (!label.starts_with(line))
      return false;

    label.remove_prefix(line.size());
    if (label.empty())
      return i + 1 == n_lines;

    if (label.front() != ' ' && label.front() != '\n')
      return false;

    label.remove_prefix(1);
  }

  return false;
}

[[gnu::pure]]
static const MaskedIcon *
GetImage(LiteIcon icon) noexcept
{
  const auto &look = UIGlobals::GetIconLook();

  switch (icon) {
  case LiteIcon::APP_POINTS:
    return &look.menu_points;
  case LiteIcon::APP_TASKS:
    return &look.menu_tasks;
  case LiteIcon::APP_GLIDER:
    return &look.menu_glider;
  case LiteIcon::APP_DEVICES:
    return &look.menu_devices;
  case LiteIcon::APP_SETTINGS:
    return &look.menu_settings;
  case LiteIcon::APP_CLOSE:
    return &look.menu_close;
  case LiteIcon::APP_QUIT:
    return &look.menu_quit;
  case LiteIcon::APP_MENUS:
    return &look.menu_menus;
  default:
    return nullptr;
  }
}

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
  const unsigned height = tile.GetHeight();

  /* the label is never cut: it takes the first of these layouts it
     fits in */
  const Font &small_font = UIGlobals::GetDialogLook().small_font_bold;
  const Font *text_font = &font;
  std::array<StaticString<64>, 2> lines;
  unsigned n_lines = 0;

  const auto two_lines_fit = [height, padding](const Font &f){
    /* the icon needs the rest */
    return height >= 2 * f.GetLineSpacing() + 2 * f.GetHeight() + 2 * padding;
  };

  /* labels of the same size look better: if the longest one of the
     menu is too wide, all of them are small */
  const bool large = font.TextSize(_("Peripherals")).width <= width;

  const struct {
    const Font &font;
    unsigned max_lines;
  } layouts[] = {
    { large ? font : small_font, 1 },
    { large ? font : small_font, 2 },
    { small_font, 1 },
    { small_font, 2 },
  };

  for (const auto &l : layouts) {
    if (l.max_lines > 1 && !two_lines_fit(l.font))
      continue;

    text_font = &l.font;
    canvas.Select(l.font);

    StaticString<64> label = caption;
    if (l.max_lines == 1)
      std::replace(label.buffer(), label.buffer() + label.length(),
                   '\n', ' ');

    n_lines = LiteTileRenderer::FitCaption(canvas, label.c_str(), width,
                                           l.max_lines, lines);
    if (IsComplete(label.c_str(), lines, n_lines))
      break;
  }

  const unsigned line_height = text_font->GetLineSpacing();
  const unsigned text_height = n_lines * line_height;

  const unsigned room = height > text_height + 3 * padding
    ? height - text_height - 3 * padding : 0;
  const unsigned icon_size = std::min({room, font.GetHeight() * 3,
                                       width});
  const bool show_icon = icon_size >= text_font->GetHeight() * 3 / 4;

  const unsigned content = text_height +
    (show_icon ? icon_size + padding : 0);
  int y = tile.top + (int(height) - int(content)) / 2;

  if (show_icon) {
    const PixelPoint center{tile.GetCenter().x, y + int(icon_size) / 2};
    if (const auto *image = GetImage(icon); image != nullptr)
      image->Draw(canvas, center, icon_size);
    else
      DrawLiteIcon(canvas, icon, center, icon_size, tint);
    y += int(icon_size + padding);
  }

  canvas.SetTextColor(text);
  canvas.SetBackgroundTransparent();
  for (unsigned i = 0; i < n_lines; ++i, y += int(line_height))
    canvas.DrawText({tile.GetCenter().x -
                     int(canvas.CalcTextWidth(lines[i])) / 2, y},
                    lines[i]);
}
