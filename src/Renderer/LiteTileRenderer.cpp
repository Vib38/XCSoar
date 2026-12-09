// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "LiteTileRenderer.hpp"
#include "Asset.hpp"
#include "Look/Colors.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Brush.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/canvas/Font.hpp"
#include "ui/canvas/Pen.hpp"

#ifdef ENABLE_OPENGL
#include "ui/canvas/opengl/RoundLines.hpp"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

/** the dark slate of the Lite charter (menu button, "Close") */
static constexpr Color COLOR_SLATE = Color(0x0f, 0x17, 0x2a);

/** the focus ring of the Lite charter */
static constexpr Color COLOR_FOCUS_RING = Color(0x25, 0x63, 0xeb);

namespace {

/**
 * Maps the 24 x 24 icon grid to the screen.  With OpenGL, the lines
 * are anti-aliased and have round ends and joins.
 */
class IconGrid {
  Canvas &canvas;
  const FloatPoint2D origin;
  const float scale;

#ifdef ENABLE_OPENGL
  RoundLines lines;
  const float radius;
#endif

public:
  IconGrid(Canvas &_canvas, PixelPoint center, unsigned size,
           [[maybe_unused]] unsigned stroke) noexcept
    :canvas(_canvas),
     origin(center.x - size / 2.f, center.y - size / 2.f),
     scale(size / 24.f)
#ifdef ENABLE_OPENGL
    , radius(stroke / 2.f)
#endif
  {}

#ifdef ENABLE_OPENGL
  void Draw(Color color) noexcept {
    lines.Draw(color);
  }
#endif

  FloatPoint2D At(float x, float y) const noexcept {
    return {origin.x + x * scale, origin.y + y * scale};
  }

  void Line(float x1, float y1, float x2, float y2) noexcept {
    const auto a = At(x1, y1), b = At(x2, y2);
#ifdef ENABLE_OPENGL
    lines.AddSegment(a, b, radius);
#else
    canvas.DrawLine(PixelPoint(int(a.x), int(a.y)),
                    PixelPoint(int(b.x), int(b.y)));
#endif
  }

  void Polyline(std::initializer_list<std::array<float, 2>> points) noexcept {
    const std::array<float, 2> *previous = nullptr;
    for (const auto &p : points) {
      if (previous != nullptr)
        Line((*previous)[0], (*previous)[1], p[0], p[1]);
      previous = &p;
    }
  }

  void Circle(float x, float y, float r) noexcept {
#ifdef ENABLE_OPENGL
    constexpr unsigned N = 24;
    for (unsigned i = 0; i < N; ++i) {
      const float a0 = 2 * float(M_PI) * i / N;
      const float a1 = 2 * float(M_PI) * (i + 1) / N;
      Line(x + r * std::cos(a0), y + r * std::sin(a0),
           x + r * std::cos(a1), y + r * std::sin(a1));
    }
#else
    const auto c = At(x, y);
    canvas.DrawCircle(PixelPoint(int(c.x), int(c.y)),
                      std::max(unsigned(r * scale), 1u));
#endif
  }

  void Rectangle(float x1, float y1, float x2, float y2) noexcept {
    Polyline({{x1, y1}, {x2, y1}, {x2, y2}, {x1, y2}, {x1, y1}});
  }

  void Dot(float x, float y) noexcept {
    Line(x, y, x, y);
  }
};

} // anonymous namespace

void
DrawLiteIcon(Canvas &canvas, LiteIcon icon, PixelPoint center,
             unsigned size, Color color) noexcept
{
  if (icon == LiteIcon::NONE)
    return;

  /* 2.2 units of the 24 unit grid, like the stroke of the prototype */
  const unsigned stroke = std::max((size * 11 + 60) / 120, 1u);

#ifndef ENABLE_OPENGL
  const Pen pen(stroke, color);
  canvas.Select(pen);
  canvas.SelectHollowBrush();
#endif

  IconGrid g(canvas, center, size, stroke);

  switch (icon) {
  case LiteIcon::NONE:
    break;

  case LiteIcon::GO:
    g.Line(5, 19, 19, 5);
    g.Polyline({{9, 5}, {19, 5}, {19, 15}});
    break;

  case LiteIcon::LANDABLE:
    /* a map pin */
    g.Polyline({{12, 21.5}, {7.5, 16}, {5.3, 12}, {5, 10}, {5.6, 7},
                {7.5, 4.5}, {12, 3}, {16.5, 4.5}, {18.4, 7}, {19, 10},
                {18.7, 12}, {16.5, 16}, {12, 21.5}});
    g.Circle(12, 10, 2.5);
    break;

  case LiteIcon::TASK:
    g.Polyline({{4, 19}, {9, 7}, {15, 15}, {20, 6}});
    break;

  case LiteIcon::GLIDER:
    /* seen from above: wing, fuselage, tail plane */
    g.Line(1.5, 9, 22.5, 9);
    g.Line(12, 4.5, 12, 20);
    g.Line(8.5, 20, 15.5, 20);
    break;

  case LiteIcon::EYE:
    g.Polyline({{2, 12}, {4.5, 9}, {8, 6.5}, {12, 5.5}, {16, 6.5},
                {19.5, 9}, {22, 12}, {19.5, 15}, {16, 17.5}, {12, 18.5},
                {8, 17.5}, {4.5, 15}, {2, 12}});
    g.Circle(12, 12, 3);
    break;

  case LiteIcon::CHART:
    g.Line(3, 20, 21, 20);
    g.Polyline({{3, 16}, {8, 10}, {12, 13}, {17, 5}, {21, 8}});
    break;

  case LiteIcon::GEAR:
    /* a wheel with eight teeth */
    g.Circle(12, 12, 2.5);
    g.Circle(12, 12, 6.5);
    g.Line(12, 2.5, 12, 5.5);
    g.Line(12, 18.5, 12, 21.5);
    g.Line(2.5, 12, 5.5, 12);
    g.Line(18.5, 12, 21.5, 12);
    g.Line(5.3f, 5.3f, 7.4f, 7.4f);
    g.Line(16.6f, 16.6f, 18.7f, 18.7f);
    g.Line(5.3f, 18.7f, 7.4f, 16.6f);
    g.Line(16.6f, 7.4f, 18.7f, 5.3f);
    break;

  case LiteIcon::INFO:
    g.Circle(12, 12, 9);
    g.Line(12, 11, 12, 17);
    g.Dot(12, 7.5);
    break;

  case LiteIcon::LOCK:
    g.Rectangle(5, 11, 19, 21);
    g.Polyline({{8, 11}, {8, 7}, {9.2f, 4.2f}, {12, 3}, {14.8f, 4.2f},
                {16, 7}, {16, 11}});
    break;

  case LiteIcon::GRID:
    g.Rectangle(3.5, 3.5, 10.5, 10.5);
    g.Rectangle(13.5, 3.5, 20.5, 10.5);
    g.Rectangle(3.5, 13.5, 10.5, 20.5);
    g.Rectangle(13.5, 13.5, 20.5, 20.5);
    break;

  case LiteIcon::MENU:
    g.Line(4, 7, 20, 7);
    g.Line(4, 12, 20, 12);
    g.Line(4, 17, 20, 17);
    break;

  case LiteIcon::BACK:
    g.Polyline({{15, 5}, {8, 12}, {15, 19}});
    break;

  case LiteIcon::CHEVRON:
    g.Polyline({{9, 5}, {16, 12}, {9, 19}});
    break;
  }

#ifdef ENABLE_OPENGL
  g.Draw(color);
#endif
}

void
FillLiteRoundRect(Canvas &canvas, PixelRect rc, unsigned radius,
                   Color color) noexcept
{
  radius = std::min({radius, rc.GetWidth() / 2, rc.GetHeight() / 2});

#ifdef ENABLE_OPENGL
  /* the inner rectangle, and a round line of the corner radius along
     its edges */
  const float r = radius;
  const float left = rc.left + r, right = rc.right - r;
  const float top = rc.top + r, bottom = rc.bottom - r;

  if (right > left && bottom > top)
    canvas.DrawFilledRectangle({int(left), int(top),
                                int(right), int(bottom)}, color);

  RoundLines lines;
  lines.AddSegment({left, top}, {right, top}, r);
  lines.AddSegment({right, top}, {right, bottom}, r);
  lines.AddSegment({right, bottom}, {left, bottom}, r);
  lines.AddSegment({left, bottom}, {left, top}, r);
  lines.Draw(color);
#else
  const Brush brush(color);
  canvas.SelectNullPen();
  canvas.Select(brush);
  canvas.DrawRoundRectangle(rc, {radius * 2, radius * 2});
#endif
}

/**
 * The icon size of a tile: a little taller than the label.
 */
static unsigned
GetIconSize(const Font &font) noexcept
{
  return font.GetHeight() * 8 / 5;
}

unsigned
LiteTileRenderer::GetMinimumButtonWidth() const noexcept
{
  unsigned width = 4 * Layout::GetTextPadding() +
    font.TextSize(caption.c_str()).width;
  if (icon != LiteIcon::NONE)
    width += GetIconSize(font) + 2 * Layout::GetTextPadding();
  return width;
}

void
LiteTileRenderer::DrawButton(Canvas &canvas, const PixelRect &rc,
                             ButtonState state) const noexcept
{
  const bool pressed = state == ButtonState::PRESSED;
  const bool focused = state == ButtonState::FOCUSED;
  const bool disabled = state == ButtonState::DISABLED;

  /* the gap between two tiles is part of each tile's rectangle */
  PixelRect tile = rc;
  tile.Grow(-int(Layout::Scale(4)));

  const unsigned radius = Layout::Scale(12);

  Color background, text;
  Color icon_tint = icon_color;

  if (!HasColors() || IsDithered()) {
    /* e-paper: white tiles with a black outline, inverted while
       focused or pressed */
    const bool inverse = pressed || focused;
    background = inverse ? COLOR_BLACK : COLOR_WHITE;
    text = inverse ? COLOR_WHITE : COLOR_BLACK;
    icon_tint = text;

    const Pen outline(Layout::ScalePenWidth(2), COLOR_BLACK);
    const Brush brush(background);
    canvas.Select(outline);
    canvas.Select(brush);
    canvas.DrawRoundRectangle(tile, {radius * 2, radius * 2});
  } else {
    switch (style) {
    case Style::LIGHT:
      background = pressed ? COLOR_SEPARATOR : COLOR_WHITE;
      text = COLOR_TEXT;
      break;

    case Style::PRIMARY:
      background = pressed ? COLOR_XCSOAR_DARK : COLOR_XCSOAR;
      text = icon_tint = COLOR_WHITE;
      break;

    case Style::DARK:
      background = pressed ? COLOR_TEXT_SECONDARY : COLOR_SLATE;
      text = icon_tint = COLOR_WHITE;
      break;

    case Style::SOFT:
      background = pressed ? COLOR_BUTTON_BORDER : COLOR_SEPARATOR;
      text = COLOR_TEXT;
      break;
    }

    /* a blue ring around the focused tile, as in the prototype; a
       white edge sets the dark tile off the darkened map */
    unsigned ring_width = 0;
    Color ring_color = COLOR_FOCUS_RING;
    if (focused)
      ring_width = Layout::Scale(2);
    else if (style == Style::DARK) {
      ring_width = std::max(Layout::Scale(1u), 1u);
      ring_color = COLOR_WHITE;
    }

    if (ring_width > 0) {
      PixelRect outer = tile;
      outer.Grow(int(ring_width));
      FillLiteRoundRect(canvas, outer, radius + ring_width, ring_color);
    }

    FillLiteRoundRect(canvas, tile, radius, background);
  }

  if (disabled) {
    text = COLOR_GRAY;
    icon_tint = COLOR_GRAY;
  }

  const unsigned padding = Layout::GetTextPadding();
  const unsigned icon_size = icon != LiteIcon::NONE
    ? GetIconSize(font)
    : 0;
  const unsigned icon_gap = icon_size > 0 ? 2 * padding : 0;

  canvas.Select(font);
  const unsigned text_width = canvas.CalcTextWidth(caption.c_str());
  const unsigned content_width = icon_size + icon_gap + text_width;

  int x = center && content_width < tile.GetWidth()
    ? tile.left + int(tile.GetWidth() - content_width) / 2
    : tile.left + int(3 * padding);
  const int cy = tile.GetCenter().y;

  if (icon_size > 0) {
    DrawLiteIcon(canvas, icon, PixelPoint(x + int(icon_size) / 2, cy),
                 icon_size, icon_tint);
    x += int(icon_size + icon_gap);
  }

  canvas.SetTextColor(text);
  canvas.SetBackgroundTransparent();
  PixelRect text_rc = tile;
  text_rc.left = x;
  text_rc.right -= int(padding);
  canvas.DrawClippedText(PixelPoint(x, cy - int(font.GetHeight()) / 2),
                         text_rc, caption.c_str());
}

/**
 * Draw the switch of a settings row: a pill, teal when on, with a
 * white knob at the "on" or "off" end.
 */
static void
DrawSwitch(Canvas &canvas, PixelRect rc, bool on) noexcept
{
  const unsigned height = rc.GetHeight();
  const unsigned knob_margin = std::max(height / 10, 1u);
  const unsigned knob = height - 2 * knob_margin;

  if (!HasColors() || IsDithered()) {
    const Pen pen(Layout::ScalePenWidth(2), COLOR_BLACK);
    const Brush brush(on ? COLOR_BLACK : COLOR_WHITE);
    canvas.Select(pen);
    canvas.Select(brush);
    canvas.DrawRoundRectangle(rc, {height, height});
  } else
    FillLiteRoundRect(canvas, rc, height / 2,
                      on ? COLOR_XCSOAR : Color(0x94, 0xa3, 0xb8));

  const int left = on
    ? rc.right - int(knob_margin + knob)
    : rc.left + int(knob_margin);
  const PixelRect knob_rc{left, rc.top + int(knob_margin),
                          left + int(knob), rc.top + int(knob_margin + knob)};
  if (!HasColors() || IsDithered()) {
    const Pen pen(Layout::ScalePenWidth(2), COLOR_BLACK);
    canvas.Select(pen);
    canvas.SelectWhiteBrush();
    canvas.DrawCircle(knob_rc.GetCenter(), knob / 2);
  } else
    FillLiteRoundRect(canvas, knob_rc, knob / 2, COLOR_WHITE);
}

void
LiteRowRenderer::DrawButton(Canvas &canvas, const PixelRect &rc,
                            ButtonState state) const noexcept
{
  LiteRow row;
  content(row);

  const bool pressed = state == ButtonState::PRESSED;
  const bool focused = state == ButtonState::FOCUSED;

  PixelRect card = rc;
  card.Grow(-int(Layout::Scale(3)));
  const unsigned radius = Layout::Scale(12);

  if (!HasColors() || IsDithered()) {
    const Pen outline(Layout::ScalePenWidth(focused ? 3 : 1), COLOR_BLACK);
    const Brush brush(pressed ? COLOR_LIGHT_GRAY : COLOR_WHITE);
    canvas.Select(outline);
    canvas.Select(brush);
    canvas.DrawRoundRectangle(card, {radius * 2, radius * 2});
  } else {
    if (focused) {
      const unsigned ring_width = Layout::Scale(2);
      PixelRect outer = card;
      outer.Grow(int(ring_width));
      FillLiteRoundRect(canvas, outer, radius + ring_width,
                        COLOR_FOCUS_RING);
    }

    FillLiteRoundRect(canvas, card, radius,
                      pressed ? COLOR_SEPARATOR : COLOR_WHITE);
  }

  const int padding = Layout::GetTextPadding();
  PixelRect content_rc = card;
  content_rc.left += 3 * padding;
  content_rc.right -= 3 * padding + int(right_margin);

  /* the trailing element */
  const int cy = card.GetCenter().y;
  switch (row.trailing) {
  case LiteRow::Trailing::NONE:
    break;

  case LiteRow::Trailing::SWITCH_OFF:
  case LiteRow::Trailing::SWITCH_ON: {
    const unsigned height = std::max(title_font.GetHeight() * 3 / 2, 1u);
    const unsigned width = height * 7 / 4;
    const PixelRect switch_rc{content_rc.right - int(width),
                              cy - int(height) / 2,
                              content_rc.right, cy + int(height) / 2};
    DrawSwitch(canvas, switch_rc,
               row.trailing == LiteRow::Trailing::SWITCH_ON);
    content_rc.right = switch_rc.left - 2 * padding;
    break;
  }

  case LiteRow::Trailing::CHEVRON: {
    const unsigned size = title_font.GetHeight();
    DrawLiteIcon(canvas, LiteIcon::CHEVRON,
                 {content_rc.right - int(size) / 2, cy}, size,
                 HasColors() ? COLOR_TEXT_SECONDARY : COLOR_BLACK);
    content_rc.right -= int(size) + 2 * padding;
    break;
  }
  }

  /* the title, and the detail line or the value below it */
  const Font &second_font = row.value.empty() ? detail_font : value_font;
  const bool has_second = !row.value.empty() || !row.detail.empty();
  const int text_height = int(title_font.GetHeight()) +
    (has_second ? int(second_font.GetHeight()) : 0);
  int y = cy - text_height / 2;

  canvas.SetBackgroundTransparent();
  canvas.Select(title_font);
  canvas.SetTextColor(HasColors() ? COLOR_TEXT : COLOR_BLACK);
  canvas.DrawClippedText({content_rc.left, y}, content_rc, row.title);
  y += int(title_font.GetHeight());

  if (!has_second)
    return;

  canvas.Select(second_font);
  if (row.value.empty()) {
    canvas.SetTextColor(HasColors() ? COLOR_TEXT_SECONDARY : COLOR_BLACK);
    canvas.DrawClippedText({content_rc.left, y}, content_rc, row.detail);
  } else
    canvas.DrawClippedText({content_rc.left, y}, content_rc, row.value);
}
