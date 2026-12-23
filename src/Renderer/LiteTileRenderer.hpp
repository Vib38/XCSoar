// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "ButtonRenderer.hpp"
#include "ui/canvas/Color.hpp"
#include "util/StaticString.hxx"

#include <cstddef>
#include <cstdint>
#include <functional>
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
  GO,
  LANDABLE,
  TASK,
  GLIDER,
  EYE,
  CHART,
  GEAR,
  INFO,
  LOCK,
  GRID,
  MENU,
  BACK,
  CHEVRON,
  CHEVRON_UP,
  CHEVRON_DOWN,
  PLUS,
  MINUS,
  CHECK,
  CROSS,
  /** the "shift" key of a keyboard: a hollow arrow up */
  SHIFT,
  /** the "erase" key of a keyboard: a tag pointing left, with a cross */
  BACKSPACE,
  /** a satellite: the GPS */
  SATELLITE,
  /** a triangle, like the traffic on the map */
  TRAFFIC,
  CLOUD,
  /** units */
  RULER,
  /** sounds and alerts */
  BELL,
  /** a display on its stand */
  SCREEN,
  FOLDER,
  /** a plug: the instruments */
  PLUG,
  /** an arrow up out of a tray: send a file */
  UPLOAD,
  /** a clock face: later */
  CLOCK,
  /** a crossed-out bell: no more alerts */
  BELL_OFF,
  /** a runway in perspective: where to land */
  RUNWAY,
  /** an arrow that ends at a target */
  DIRECT_TO,
  /** three points joined by legs: a task */
  ROUTE,
  /** the outline of an area with its inner border: an airspace */
  ZONE,
  /** a glider with long wings, seen from above */
  SAILPLANE,
  /** the power symbol: quit */
  POWER,
  /** a dial with its needle: the instruments */
  DIAL,
  /** a shield: safety */
  SHIELD,
  /** a globe: language */
  GLOBE,
  /** a large and a small A: text size */
  TEXT,
  /** a head and shoulders: the pilot */
  PERSON,
  /** two summits: terrain */
  MOUNTAIN,
  /** a dashed outline around a point: terrain reach */
  REACH,
  /** two waves above each other: lee waves */
  WAVE,
  /** arcs above a dot: a wireless network */
  WIFI,
  /** a folded map */
  MAP,
  /** circles with a sweep and a target */
  RADAR,
  /** a circle with a dot and four ticks: back to the own position */
  LOCATE,

  /* the coloured icons of the menu; these are images, drawn by
     MenuTileRenderer */
  APP_POINTS,
  APP_TASKS,
  APP_GLIDER,
  APP_DEVICES,
  APP_SETTINGS,
  APP_CLOSE,
  APP_QUIT,
  APP_MENUS,
};

/**
 * The margin between a #LiteTileRenderer button's edge and the tile
 * it draws.
 */
[[gnu::pure]]
unsigned
GetLiteTileInset() noexcept;

/**
 * The margin between the edge of a row drawn by DrawLiteRow() and its
 * content: the title, the switch, the chevron.  Buttons placed on a
 * row line up with that content.
 */
[[gnu::pure]]
unsigned
GetLiteRowContentInset() noexcept;

/**
 * Draw @p icon centred on @p center, @p size pixels wide, with
 * lines of colour @p color.
 */
void
DrawLiteIcon(Canvas &canvas, LiteIcon icon, PixelPoint center,
             unsigned size, Color color) noexcept;

/**
 * Draw @p icon in @p color on a round, pale shade of that colour:
 * the badge of a menu row.
 */
void
DrawLiteBadge(Canvas &canvas, LiteIcon icon, PixelPoint center,
              unsigned size, Color color) noexcept;

/**
 * Fill @p rc with round corners of @p radius; with OpenGL, the
 * corners are anti-aliased.
 */
/**
 * Draw the white rounded tag that carries text on the map: field
 * names, the map scale, the flight mode.
 */
void
DrawLiteTag(Canvas &canvas, const PixelRect &rc) noexcept;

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

/**
 * What a #LiteRowRenderer shows; filled again on every paint, so the
 * row follows the setting it stands for.
 */
struct LiteRow {
  enum class Trailing : uint8_t {
    NONE,
    /** a switch, off */
    SWITCH_OFF,
    /** a switch, on */
    SWITCH_ON,
    /** a chevron: the row opens another page */
    CHEVRON,
    /** a tick: the chosen one of several rows */
    CHECK,
  };

  StaticString<64> title;
  StaticString<64> detail;

  /** a large value below the title, e.g. "40 L": the title becomes a
      small label, the number is large and the unit after the last
      space small; a detail is then shown right of the label */
  StaticString<32> value;

  /** a short bold text on the right, before the trailing element,
      e.g. an arrival height */
  StaticString<32> right;

  Trailing trailing = Trailing::NONE;

  /** an icon in a tinted rounded square on the left, like the
      prototype's link rows */
  LiteIcon icon = LiteIcon::NONE;
  Color icon_color = COLOR_BLACK, icon_background = COLOR_WHITE;

  /** the function is not available: grey text */
  bool disabled = false;

  /** the value is out of limits: red value, the detail says why */
  bool warning = false;

  LiteRow() noexcept {
    title.clear();
    detail.clear();
    value.clear();
    right.clear();
  }
};

/**
 * Draw a row of an XCSoar Lite settings page or list into @p rc.
 *
 * @param right_margin the width kept free on the right, e.g. for -/+
 * buttons
 */
void
DrawLiteRow(Canvas &canvas, const PixelRect &rc, const LiteRow &row,
            ButtonState state, const Font &title_font,
            const Font &detail_font, const Font &value_font,
            unsigned right_margin=0) noexcept;

/**
 * A row of an XCSoar Lite settings page: a white card with a bold
 * title, a smaller detail line or a large value, and a switch or a
 * chevron on the right.
 */
class LiteRowRenderer final : public ButtonRenderer {
public:
  using Content = std::function<void(LiteRow &row)>;

private:
  const Font &title_font, &detail_font, &value_font;
  const Content content;

  /** the width kept free on the right, e.g. for -/+ buttons */
  const unsigned right_margin;

public:
  LiteRowRenderer(const Font &_title_font, const Font &_detail_font,
                  const Font &_value_font, Content _content,
                  unsigned _right_margin=0) noexcept
    :title_font(_title_font), detail_font(_detail_font),
     value_font(_value_font), content(std::move(_content)),
     right_margin(_right_margin) {}

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override;
};
