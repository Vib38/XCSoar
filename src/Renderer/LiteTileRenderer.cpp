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
#include "ui/canvas/TextWrapper.hpp"
#include "util/UTF8.hpp"

#ifdef ENABLE_OPENGL
#include "ui/canvas/opengl/RoundLines.hpp"
#endif

#include <algorithm>
#include <array>
#include <initializer_list>
#include <string_view>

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
#ifndef ENABLE_OPENGL
  Canvas &canvas;
#endif
  const FloatPoint2D origin;
  const float scale;

#ifdef ENABLE_OPENGL
  RoundLines lines;
  const float radius;
#endif

public:
  IconGrid([[maybe_unused]] Canvas &_canvas, PixelPoint center,
           unsigned size, [[maybe_unused]] unsigned stroke) noexcept
    :
#ifndef ENABLE_OPENGL
     canvas(_canvas),
#endif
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

  void Rectangle(float x1, float y1, float x2, float y2) noexcept {
    Polyline({{x1, y1}, {x2, y1}, {x2, y2}, {x1, y2}, {x1, y1}});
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

  case LiteIcon::LOCK:
    g.Rectangle(5, 11, 19, 21);
    g.Polyline({{8, 11}, {8, 7}, {9.2f, 4.2f}, {12, 3}, {14.8f, 4.2f},
                {16, 7}, {16, 11}});
    break;

  case LiteIcon::MENU:
    g.Line(4, 7, 20, 7);
    g.Line(4, 12, 20, 12);
    g.Line(4, 17, 20, 17);
    break;

  case LiteIcon::CHEVRON_UP:
    g.Polyline({{5, 15}, {12, 8}, {19, 15}});
    break;

  case LiteIcon::CHEVRON_DOWN:
    g.Polyline({{5, 9}, {12, 16}, {19, 9}});
    break;
  }

#ifdef ENABLE_OPENGL
  g.Draw(color);
#endif
}

unsigned
GetLiteTileInset() noexcept
{
  return Layout::Scale(4);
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

/**
 * @p text cut after the last character that fits in @p width with
 * an ellipsis, at the end of a word where one ends late enough.
 */
static void
TruncateCaption(Canvas &canvas, std::string_view text, unsigned width,
                StaticString<64> &dest) noexcept
{
  static constexpr std::string_view ellipsis = "\xe2\x80\xa6";

  /* on one line: a line break of the label becomes a space */
  StaticString<64> flat;
  flat.assign(text.substr(0, std::min(text.size(), flat.capacity() - 1)));
  for (char *p = flat.buffer(); *p != '\0'; ++p)
    if (*p == '\n')
      *p = ' ';
  CropIncompleteUTF8(flat.buffer());
  text = flat.c_str();

  /* the longest prefix, whole characters only, that fits with the
     ellipsis */
  std::size_t fit = 0;
  for (std::size_t i = 0; i < text.size();) {
    const std::size_t next = i + std::max<std::size_t>(
      SequenceLengthUTF8(text[i]), 1);
    dest.assign(text.substr(0, std::min(next, text.size())));
    dest.append(ellipsis);
    if (canvas.CalcTextWidth(dest) > width)
      break;
    fit = std::min(next, text.size());
    i = next;
  }

  /* rather the end of a word, if that keeps most of the text */
  const auto space = text.substr(0, fit).rfind(' ');
  if (space != text.npos && space >= fit * 2 / 3)
    fit = space;

  std::string_view head = text.substr(0, fit);
  while (!head.empty() && (head.back() == ' ' || head.back() == '-'))
    head.remove_suffix(1);

  dest.assign(head);
  dest.append(ellipsis);
}

unsigned
LiteTileRenderer::FitCaption(Canvas &canvas, std::string_view text,
                             unsigned width, unsigned max_lines,
                             std::span<StaticString<64>> lines) noexcept
{
  const auto wrapped = WrapText(canvas, width, text);
  const unsigned n = std::min({unsigned(wrapped.lines.size()), max_lines,
                               unsigned(lines.size())});

  for (unsigned i = 0; i < n; ++i) {
    const bool last = i + 1 == n;
    const auto &line = wrapped.lines[i];

    /* the last line holds the rest of the text if more lines would
       be needed */
    const std::string_view rest = last
      ? text.substr(line.start)
      : line.GetText(text);
    const bool truncated = last && n < wrapped.lines.size();

    if (!truncated && canvas.CalcTextWidth(rest) <= width)
      lines[i].assign(rest);
    else
      TruncateCaption(canvas, rest, width, lines[i]);
  }

  return n;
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
  tile.Grow(-int(GetLiteTileInset()));

  /* no larger than half the tile: a narrow key is a pill, and the
     memory canvas draws no corner wider than the tile */
  const unsigned radius = std::min({Layout::Scale(12u),
                                    tile.GetWidth() / 2,
                                    tile.GetHeight() / 2});

  Color background, text;
  Color icon_tint = icon_color;

  if (!HasColors() || IsDithered()) {
    /* e-paper: white tiles with a black outline, inverted while
       focused or pressed */
    const bool inverse = pressed || focused;
    background = inverse ? COLOR_BLACK : COLOR_WHITE;
    text = inverse ? COLOR_WHITE : COLOR_BLACK;
    icon_tint = text;

    /* the main action has a thicker outline */
    const Pen outline(Layout::ScalePenWidth(style == Style::PRIMARY ? 4 : 2),
                      COLOR_BLACK);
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
      background = pressed ? COLOR_SEPARATOR : COLOR_WHITE;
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
    } else if (style == Style::SOFT) {
      /* the prototype's 2 px outline */
      ring_width = std::max(Layout::Scale(1u), 1u);
      ring_color = COLOR_SEPARATOR;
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

  /* the label on as many lines as the tile holds, broken between
     words; what still does not fit ends with an ellipsis */
  canvas.Select(font);
  const int margin = int(3 * padding);
  const int available = std::max(int(tile.GetWidth()) -
                                 (center ? 2 : 4) * int(padding) -
                                 int(icon_size + icon_gap), 1);
  const unsigned line_height = font.GetLineSpacing();
  const unsigned text_height = tile.GetHeight() > 2 * padding
    ? tile.GetHeight() - 2 * padding
    : 0;
  const unsigned max_lines =
    std::clamp(text_height / std::max(line_height, 1u), 1u,
               unsigned(MAX_CAPTION_LINES));

  std::array<StaticString<64>, MAX_CAPTION_LINES> lines;
  const unsigned n_lines = FitCaption(canvas, caption.c_str(),
                                      unsigned(available), max_lines,
                                      lines);

  unsigned text_width = 0;
  for (unsigned i = 0; i < n_lines; ++i)
    text_width = std::max(text_width, canvas.CalcTextWidth(lines[i]));

  const unsigned content_width = icon_size + icon_gap + text_width;
  int x = center && content_width < tile.GetWidth()
    ? tile.left + int(tile.GetWidth() - content_width) / 2
    : tile.left + margin;
  const int cy = tile.GetCenter().y;

  if (icon_size > 0) {
    DrawLiteIcon(canvas, icon, PixelPoint(x + int(icon_size) / 2, cy),
                 icon_size, icon_tint);
    x += int(icon_size + icon_gap);
  }

  canvas.SetTextColor(text);
  canvas.SetBackgroundTransparent();
  int y = cy - int(n_lines * line_height) / 2 +
    int(line_height - font.GetHeight()) / 2;
  for (unsigned i = 0; i < n_lines; ++i, y += int(line_height)) {
    /* each line centred in the text column, like the old buttons */
    const int line_x = center
      ? x + int(text_width - canvas.CalcTextWidth(lines[i])) / 2
      : x;
    canvas.DrawText({line_x, y}, lines[i]);
  }
}
