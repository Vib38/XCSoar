// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "ButtonRenderer.hpp"
#include "ui/canvas/Color.hpp"
#include "util/StaticString.hxx"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

class Font;
struct PixelPoint;
struct PixelRect;

/**
 * The line icons of the XCSoar Lite menu, drawn on a 24 x 24 grid.
 */
enum class LiteIcon : uint8_t {
  NONE,
  LOCK,
  MENU,
  CHEVRON_UP,
  CHEVRON_DOWN,
};

/**
 * The margin between a #LiteTileRenderer button's edge and the tile
 * it draws.
 */
[[gnu::pure]]
unsigned
GetLiteTileInset() noexcept;

/**
 * Draw @p icon centred on @p center, @p size pixels wide, with
 * lines of colour @p color.
 */
void
DrawLiteIcon(Canvas &canvas, LiteIcon icon, PixelPoint center,
             unsigned size, Color color) noexcept;

/**
 * Fill @p rc with round corners of @p radius; with OpenGL, the
 * corners are anti-aliased.
 */
void
FillLiteRoundRect(Canvas &canvas, PixelRect rc, unsigned radius,
                  Color color) noexcept;

/**
 * A rounded tile of the XCSoar Lite menu: an optional icon and a
 * bold label.  On e-paper the tile is white with a black outline.
 */
class LiteTileRenderer final : public ButtonRenderer {
public:
  enum class Style : uint8_t {
    /** white tile, dark label, coloured icon */
    LIGHT,
    /** teal tile, white label: the main action */
    PRIMARY,
    /** dark slate tile, white label */
    DARK,
    /** white tile with a light grey outline, to sit on a white
        card: the secondary action */
    SOFT,
  };

private:
  const Font &font;
  const StaticString<64> caption;
  const LiteIcon icon;
  const Color icon_color;
  const Style style;
  const bool center;

public:
  /**
   * @param _icon_color the icon colour of a #Style::LIGHT tile; the
   * other styles draw a white icon
   * @param _center centre icon and label instead of aligning them
   * on the left
   */
  LiteTileRenderer(const Font &_font, const char *_caption,
                   LiteIcon _icon, Color _icon_color,
                   Style _style, bool _center=false) noexcept
    :font(_font), caption(_caption), icon(_icon),
     icon_color(_icon_color), style(_style), center(_center) {}

  [[gnu::pure]]
  unsigned GetMinimumButtonWidth() const noexcept override;

  static constexpr std::size_t MAX_CAPTION_LINES = 3;

  /**
   * Break @p text into at most @p max_lines lines no wider than
   * @p width, between words; the last line ends with an ellipsis
   * when the text does not fit.  The font must be selected.
   *
   * @return the number of lines
   */
  static unsigned FitCaption(Canvas &canvas, std::string_view text,
                             unsigned width, unsigned max_lines,
                             std::span<StaticString<64>> lines) noexcept;

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override;
};
