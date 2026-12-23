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
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <string_view>

/** the dark slate of the Lite charter (menu button, "Close") */
static constexpr Color COLOR_SLATE = Color(0x0f, 0x17, 0x2a);

/** the focus ring of the Lite charter */
static constexpr Color COLOR_FOCUS_RING = Color(0x25, 0x63, 0xeb);

/** the margin between a settings row's edge and its card */
static unsigned
GetCardInset() noexcept
{
  return Layout::Scale(3);
}

static unsigned
GetCardRadius() noexcept
{
  return Layout::Scale(12);
}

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

  void Circle(float x, float y, float r) noexcept {
#ifdef ENABLE_OPENGL
    constexpr unsigned N = 48;
    for (unsigned i = 0; i < N; ++i) {
      const float a0 = 2 * float(std::numbers::pi) * i / N;
      const float a1 = 2 * float(std::numbers::pi) * (i + 1) / N;
      Line(x + r * std::cos(a0), y + r * std::sin(a0),
           x + r * std::cos(a1), y + r * std::sin(a1));
    }
#else
    const auto c = At(x, y);
    canvas.DrawCircle(PixelPoint(int(c.x), int(c.y)),
                      std::max(unsigned(r * scale), 1u));
#endif
  }

  /**
   * An arc, clockwise on the screen from 3 o'clock [degrees].
   */
  void Arc(float x, float y, float r, float start, float end) noexcept {
    constexpr unsigned N = 32;
    for (unsigned i = 0; i < N; ++i) {
      constexpr float RAD = float(std::numbers::pi) / 180;
      const float a0 = (start + (end - start) * i / N) * RAD;
      const float a1 = (start + (end - start) * (i + 1) / N) * RAD;
      Line(x + r * std::cos(a0), y + r * std::sin(a0),
           x + r * std::cos(a1), y + r * std::sin(a1));
    }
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

  case LiteIcon::CHEVRON_UP:
    g.Polyline({{5, 15}, {12, 8}, {19, 15}});
    break;

  case LiteIcon::CHEVRON_DOWN:
    g.Polyline({{5, 9}, {12, 16}, {19, 9}});
    break;

  case LiteIcon::PLUS:
    /* drawn, not typed: a glyph sits on the text baseline, below the
       centre of the button */
    g.Polyline({{12, 7}, {12, 17}});
    g.Polyline({{7, 12}, {17, 12}});
    break;

  case LiteIcon::MINUS:
    g.Polyline({{7, 12}, {17, 12}});
    break;

  case LiteIcon::CHECK:
    g.Polyline({{5, 12.5f}, {10, 17.5f}, {19, 7}});
    break;

  case LiteIcon::CROSS:
    g.Polyline({{6, 6}, {18, 18}});
    g.Polyline({{18, 6}, {6, 18}});
    break;

  case LiteIcon::SHIFT:
    g.Polyline({{12, 4}, {20, 12.5f}, {15.5f, 12.5f}, {15.5f, 19},
                {8.5f, 19}, {8.5f, 12.5f}, {4, 12.5f}, {12, 4}});
    break;

  case LiteIcon::BACKSPACE:
    g.Polyline({{9, 5}, {21, 5}, {21, 19}, {9, 19}, {2.5f, 12}, {9, 5}});
    g.Line(12, 9, 18, 15);
    g.Line(18, 9, 12, 15);
    break;

  case LiteIcon::SATELLITE:
    /* a body between two solar panels, and its antenna */
    g.Rectangle(9, 8, 15, 14);
    g.Rectangle(2, 9, 7, 13);
    g.Rectangle(17, 9, 22, 13);
    g.Line(7, 11, 9, 11);
    g.Line(15, 11, 17, 11);
    g.Line(12, 14, 12, 17);
    g.Polyline({{8.5f, 20.5f}, {12, 17}, {15.5f, 20.5f}});
    break;

  case LiteIcon::TRAFFIC:
    g.Polyline({{12, 3}, {20, 19}, {4, 19}, {12, 3}});
    break;

  case LiteIcon::CLOUD:
    g.Polyline({{7, 18}, {17, 18}, {19.8f, 16.8f}, {21, 14}, {19.8f, 11.2f},
                {17, 10}, {15.2f, 6.7f}, {12, 5}, {8.2f, 5.8f}, {5.4f, 11.5f},
                {3.9f, 12.5f}, {3.5f, 14.5f}, {4.5f, 16.9f}, {7, 18}});
    break;

  case LiteIcon::RULER:
    g.Polyline({{3, 17}, {17, 3}, {21, 7}, {7, 21}, {3, 17}});
    g.Line(7, 13, 9, 15);
    g.Line(10, 10, 12, 12);
    g.Line(13, 7, 15, 9);
    break;

  case LiteIcon::BELL:
    g.Polyline({{6, 16}, {6, 11}, {7.8f, 6.8f}, {12, 5}, {16.2f, 6.8f},
                {18, 11}, {18, 16}, {20, 18}, {4, 18}, {6, 16}});
    g.Line(10, 21, 14, 21);
    break;

  case LiteIcon::BELL_OFF:
    g.Polyline({{6, 16}, {6, 11}, {7.8f, 6.8f}, {12, 5}, {16.2f, 6.8f},
                {18, 11}, {18, 16}, {20, 18}, {4, 18}, {6, 16}});
    g.Line(3, 3, 21, 21);
    break;

  case LiteIcon::CLOCK:
    g.Circle(12, 12, 9);
    g.Polyline({{12, 7}, {12, 12}, {15.5f, 14}});
    break;

  case LiteIcon::SCREEN:
    g.Rectangle(3, 4, 21, 17);
    g.Line(8, 21, 16, 21);
    break;

  case LiteIcon::FOLDER:
    g.Polyline({{3, 6}, {9, 6}, {11, 8}, {21, 8}, {21, 19}, {3, 19},
                {3, 6}});
    break;

  case LiteIcon::PLUG:
    g.Line(9, 2, 9, 8);
    g.Line(15, 2, 15, 8);
    g.Polyline({{6, 8}, {18, 8}, {18, 12}, {16.2f, 16.2f}, {12, 18},
                {7.8f, 16.2f}, {6, 12}, {6, 8}});
    g.Line(12, 18, 12, 22);
    break;

  case LiteIcon::RUNWAY:
    g.Polyline({{9, 3}, {15, 3}, {21, 21}, {3, 21}, {9, 3}});
    g.Line(12, 6.5f, 12, 8);
    g.Line(12, 11.5f, 12, 13.5f);
    g.Line(12, 17, 12, 19.5f);
    break;

  case LiteIcon::DIRECT_TO:
    g.Line(2, 12, 11, 12);
    g.Polyline({{7.5f, 8}, {11.5f, 12}, {7.5f, 16}});
    g.Circle(18.5f, 12, 3.5f);
    break;

  case LiteIcon::ROUTE:
    g.Circle(4.5f, 18.5f, 2.5f);
    g.Circle(11, 5.5f, 2.5f);
    g.Circle(19.5f, 15.5f, 2.5f);
    g.Line(5.6f, 16.3f, 9.9f, 7.7f);
    g.Line(12.6f, 7.4f, 17.9f, 13.6f);
    break;

  case LiteIcon::ZONE:
    g.Polyline({{12, 2.5f}, {21.5f, 9}, {18, 20.5f}, {6, 20.5f},
                {2.5f, 9}, {12, 2.5f}});
    g.Line(12, 8, 12, 13);
    g.Dot(12, 16.5f);
    break;

  case LiteIcon::SAILPLANE:
    g.Polyline({{0.8f, 10.5f}, {12, 8.5f}, {23.2f, 10.5f}});
    g.Line(12, 4.5f, 12, 20);
    g.Line(8.8f, 20, 15.2f, 20);
    break;

  case LiteIcon::LOCATE:
    g.Circle(12, 12, 6.5f);
    g.Circle(12, 12, 1);
    g.Line(12, 2, 12, 5.5f);
    g.Line(12, 18.5f, 12, 22);
    g.Line(2, 12, 5.5f, 12);
    g.Line(18.5f, 12, 22, 12);
    break;

  case LiteIcon::POWER:
    g.Arc(12, 13, 8.5f, -55, 235);
    g.Line(12, 2.5f, 12, 11.5f);
    break;

  case LiteIcon::DIAL:
    g.Circle(12, 12, 9.5f);
    g.Line(12, 12, 16.2f, 7.8f);
    g.Line(4.8f, 12, 6.2f, 12);
    g.Line(12, 4.8f, 12, 6.2f);
    g.Line(17.8f, 12, 19.2f, 12);
    break;

  case LiteIcon::SHIELD:
    g.Polyline({{12, 2.5f}, {20, 5.5f}, {20, 11.5f}, {19, 15}, {16.5f, 18.5f},
                {12, 21.5f}, {7.5f, 18.5f}, {5, 15}, {4, 11.5f}, {4, 5.5f},
                {12, 2.5f}});
    g.Polyline({{8.5f, 12}, {11, 14.5f}, {15.5f, 9.5f}});
    break;

  case LiteIcon::GLOBE:
    g.Circle(12, 12, 9.5f);
    g.Line(2.5f, 12, 21.5f, 12);
    g.Arc(3.2f, 12, 13, -47, 47);
    g.Arc(20.8f, 12, 13, 133, 227);
    break;

  case LiteIcon::TEXT:
    g.Polyline({{1.5f, 19.5f}, {8, 3.5f}, {14.5f, 19.5f}});
    g.Line(4, 13.5f, 12, 13.5f);
    g.Polyline({{15.8f, 19.5f}, {19.2f, 11}, {22.6f, 19.5f}});
    g.Line(17, 16.8f, 21.4f, 16.8f);
    break;

  case LiteIcon::PERSON:
    g.Circle(12, 7.5f, 4.5f);
    g.Arc(12, 21.5f, 8.5f, 180, 360);
    g.Line(3.5f, 21.5f, 20.5f, 21.5f);
    break;

  case LiteIcon::MOUNTAIN:
    g.Polyline({{1.5f, 20}, {9, 5}, {13.8f, 14.5f}});
    g.Polyline({{11.5f, 20}, {16.5f, 10}, {22.5f, 20}, {1.5f, 20}});
    break;

  case LiteIcon::WAVE:
    for (const float y : {8.f, 16.f}) {
      constexpr unsigned N = 24;
      for (unsigned k = 0; k < N; ++k) {
        constexpr float STEP = 4 * float(std::numbers::pi) / N;
        g.Line(2 + 20.f * k / N, y - 3 * std::sin(k * STEP),
               2 + 20.f * (k + 1) / N, y - 3 * std::sin((k + 1) * STEP));
      }
    }
    break;

  case LiteIcon::WIFI:
    g.Arc(12, 19, 14, 225, 315);
    g.Arc(12, 19, 8.5f, 225, 315);
    g.Circle(12, 18.2f, 1);
    break;

  case LiteIcon::MAP:
    g.Polyline({{2.5f, 6}, {8.8f, 3}, {15.2f, 6}, {21.5f, 3}, {21.5f, 18},
                {15.2f, 21}, {8.8f, 18}, {2.5f, 21}, {2.5f, 6}});
    g.Line(8.8f, 3, 8.8f, 18);
    g.Line(15.2f, 6, 15.2f, 21);
    break;

  case LiteIcon::RADAR:
    g.Circle(12, 12, 9.5f);
    g.Circle(12, 12, 4.5f);
    g.Line(12, 12, 18.5f, 5.5f);
    g.Dot(6.8f, 9);
    break;

  case LiteIcon::REACH:
    for (unsigned k = 0; k < 6; ++k)
      g.Arc(12, 12, 9.5f, k * 60.f, k * 60.f + 32);
    g.Circle(12, 12, 2.2f);
    break;

  case LiteIcon::APP_POINTS:
  case LiteIcon::APP_TASKS:
  case LiteIcon::APP_GLIDER:
  case LiteIcon::APP_DEVICES:
  case LiteIcon::APP_SETTINGS:
  case LiteIcon::APP_CLOSE:
  case LiteIcon::APP_QUIT:
  case LiteIcon::APP_MENUS:
    /* not a line drawing */
    break;

  case LiteIcon::UPLOAD:
    g.Line(12, 15, 12, 4);
    g.Polyline({{7, 9}, {12, 4}, {17, 9}});
    g.Polyline({{4, 15}, {4, 20}, {20, 20}, {20, 15}});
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

unsigned
GetLiteRowContentInset() noexcept
{
  /* clear of the rounded corners, like the prototype's cards */
  return GetCardInset() +
    std::max(3 * Layout::GetTextPadding(), GetCardRadius());
}

void
DrawLiteTag(Canvas &canvas, const PixelRect &rc) noexcept
{
  const unsigned radius = std::min(Layout::Scale(6u), rc.GetHeight() / 2);

  if (!HasColors() || IsDithered()) {
    canvas.SelectBlackPen();
    canvas.SelectWhiteBrush();
    canvas.DrawRoundRectangle(rc, {radius * 2, radius * 2});
    return;
  }

  /* a hairline sets it off snow and pale relief */
  PixelRect outer = rc;
  outer.Grow(int(std::max(Layout::ScaleFinePenWidth(1), 1u)));
  FillLiteRoundRect(canvas, outer, radius + 1, Color(0xcb, 0xd5, 0xe1));
  FillLiteRoundRect(canvas, rc, radius, COLOR_WHITE);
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

    if (disabled && style != Style::SOFT)
      background = COLOR_SEPARATOR;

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
    /* readable on the pale tile, but clearly not a button to touch */
    text = icon_tint = HasColors() && !IsDithered()
      ? COLOR_TEXT_SECONDARY
      : COLOR_GRAY;
  }

  const unsigned padding = Layout::GetTextPadding();
  /* like the rows of the pages: the icon of a left-aligned tile sits
     in a rounded square of its own pale tint */
  const bool badge = icon != LiteIcon::NONE && !center && !disabled &&
    HasColors() && !IsDithered();
  const unsigned icon_size = icon != LiteIcon::NONE
    ? (badge
       ? std::min(font.GetHeight() * 9 / 4, tile.GetHeight() * 2 / 3)
       : GetIconSize(font))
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
    const PixelPoint icon_center(x + int(icon_size) / 2, cy);
    if (badge) {
      const int half = int(icon_size) / 2;
      /* one part of the icon's colour in eight, on the tile */
      const auto Mix = [&](uint8_t a, uint8_t b) {
        return uint8_t((unsigned(a) + 7u * b) / 8u);
      };
      FillLiteRoundRect(canvas,
                        {icon_center.x - half, icon_center.y - half,
                         icon_center.x + half, icon_center.y + half},
                        icon_size / 3,
                        Color(Mix(icon_tint.Red(), background.Red()),
                              Mix(icon_tint.Green(), background.Green()),
                              Mix(icon_tint.Blue(), background.Blue())));
      DrawLiteIcon(canvas, icon, icon_center, icon_size * 3 / 5, icon_tint);
    } else
      DrawLiteIcon(canvas, icon, icon_center, icon_size, icon_tint);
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
DrawLiteBadge(Canvas &canvas, LiteIcon icon, PixelPoint center,
              unsigned size, Color color) noexcept
{
  const auto pale = [](unsigned c) {
    return uint8_t(255 - (255 - c) * 13 / 100);
  };

  if (HasColors() && !IsDithered())
    FillLiteRoundRect(canvas, PixelRect::Centered(center, {size, size}),
                      size / 2,
                      Color(pale(color.Red()), pale(color.Green()),
                            pale(color.Blue())));

  DrawLiteIcon(canvas, icon, center, size * 3 / 5,
               HasColors() && !IsDithered() ? color : COLOR_BLACK);
}

void
LiteRowRenderer::DrawButton(Canvas &canvas, const PixelRect &rc,
                            ButtonState state) const noexcept
{
  LiteRow row;
  content(row);

  DrawLiteRow(canvas, rc, row, state, title_font, detail_font, value_font,
              right_margin);
}

void
DrawLiteRow(Canvas &canvas, const PixelRect &rc, const LiteRow &row,
            ButtonState state, const Font &title_font,
            const Font &detail_font, const Font &value_font,
            unsigned right_margin) noexcept
{
  const bool pressed = state == ButtonState::PRESSED;
  const bool focused = state == ButtonState::FOCUSED && HasCursorKeys();

  PixelRect card = rc;
  card.Grow(-int(GetCardInset()));
  const unsigned radius = GetCardRadius();

  if (!HasColors() || IsDithered()) {
    const Pen outline(Layout::ScalePenWidth(focused ? 3 : 1), COLOR_BLACK);
    const Brush brush(pressed ? COLOR_LIGHT_GRAY : COLOR_WHITE);
    canvas.Select(outline);
    canvas.Select(brush);
    canvas.DrawRoundRectangle(card, {radius * 2, radius * 2});
  } else {
    /* the pale accent, like the cursor row of a list */
    FillLiteRoundRect(canvas, card, radius,
                      pressed
                      ? COLOR_SEPARATOR
                      : (focused ? COLOR_XCSOAR_LIGHT : COLOR_WHITE));
  }

  const int padding = Layout::GetTextPadding();
  const int inset = int(GetLiteRowContentInset() - GetCardInset());
  PixelRect content_rc = card;
  content_rc.left += inset;
  content_rc.right -= inset + int(right_margin);

  /* the trailing element */
  const int cy = card.GetCenter().y;
  switch (row.trailing) {
  case LiteRow::Trailing::NONE:
    break;

  case LiteRow::Trailing::SWITCH_OFF:
  case LiteRow::Trailing::SWITCH_ON: {
    /* the prototype's 56 x 32 switch on a 64 high card */
    const unsigned height = std::max(card.GetHeight() / 2, 1u);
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

  case LiteRow::Trailing::CHECK: {
    const unsigned size = title_font.GetHeight() * 3 / 2;
    DrawLiteIcon(canvas, LiteIcon::CHECK,
                 {content_rc.right - int(size) / 2, cy}, size,
                 HasColors() && !IsDithered() ? COLOR_XCSOAR : COLOR_BLACK);
    content_rc.right -= int(size) + 2 * padding;
    break;
  }
  }

  /* the short text on the right */
  if (!row.right.empty()) {
    canvas.Select(title_font);
    canvas.SetBackgroundTransparent();
    canvas.SetTextColor(row.disabled
                        ? COLOR_GRAY
                        : (HasColors() ? COLOR_TEXT : COLOR_BLACK));
    const int width = canvas.CalcTextWidth(row.right);
    canvas.DrawText({content_rc.right - width,
                     cy - int(title_font.GetHeight()) / 2},
                    row.right);
    content_rc.right -= width + 2 * padding;
  }

  /* the icon in its tinted square */
  if (row.icon != LiteIcon::NONE) {
    const unsigned box = card.GetHeight() * 5 / 8;
    const PixelRect box_rc{content_rc.left, cy - int(box) / 2,
                           content_rc.left + int(box), cy + int(box) / 2};
    DrawLiteBadge(canvas, row.icon, box_rc.GetCenter(), box, row.icon_color);
    content_rc.left = box_rc.right + inset * 3 / 4;
  }

  const bool has_value = !row.value.empty();

  /* a value row: a small label above a large value */
  const Font &label_font = has_value ? detail_font : title_font;
  const Font &second_font = has_value ? value_font : detail_font;
  const bool has_second = has_value || !row.detail.empty();
  const int text_height = int(label_font.GetHeight()) +
    (has_second ? int(second_font.GetHeight()) : 0);
  int y = cy - text_height / 2;

  canvas.SetBackgroundTransparent();
  canvas.Select(label_font);
  const Color text_color = row.disabled
    ? COLOR_GRAY
    : (HasColors() ? COLOR_TEXT : COLOR_BLACK);
  const Color secondary_color = row.disabled
    ? COLOR_GRAY
    : (HasColors() ? COLOR_TEXT_SECONDARY : COLOR_BLACK);
  canvas.SetTextColor(has_value ? secondary_color : text_color);
  canvas.DrawClippedText({content_rc.left, y}, content_rc, row.title);

  /* red for a value out of limits (the detail says why in words) */
  const Color warning_color = HasColors() && !IsDithered()
    ? Color(0xdc, 0x26, 0x26)
    : COLOR_BLACK;
  const Color detail_color = row.warning ? warning_color : secondary_color;

  if (has_value && !row.detail.empty()) {
    /* the detail goes right of the label, the value below */
    const int title_width = canvas.CalcTextWidth(row.title);
    PixelRect detail_rc = content_rc;
    detail_rc.left += title_width + 2 * padding;
    canvas.SetTextColor(detail_color);
    canvas.DrawClippedText({detail_rc.left, y}, detail_rc, row.detail);
  }

  y += int(label_font.GetHeight());

  if (!has_second)
    return;

  if (!has_value) {
    canvas.Select(detail_font);
    canvas.SetTextColor(detail_color);
    canvas.DrawClippedText({content_rc.left, y}, content_rc, row.detail);
    return;
  }

  /* the number large, the unit after the last space small, sitting on
     the same line */
  const std::string_view value = row.value.c_str();
  const auto space = value.rfind(' ');
  const std::string_view number = space == value.npos
    ? value
    : value.substr(0, space);

  canvas.Select(value_font);
  canvas.SetTextColor(row.warning ? warning_color : text_color);
  StaticString<32> number_buffer;
  number_buffer.assign(number);
  canvas.DrawClippedText({content_rc.left, y}, content_rc, number_buffer);

  if (space != value.npos) {
    const int number_width = canvas.CalcTextWidth(number_buffer);
    PixelRect unit_rc = content_rc;
    unit_rc.left += number_width + padding;
    const int unit_y = y + int(value_font.GetHeight()) -
      int(detail_font.GetHeight()) - int(value_font.GetHeight()) / 8;
    canvas.Select(detail_font);
    canvas.SetTextColor(row.warning ? warning_color : secondary_color);
    canvas.DrawClippedText({unit_rc.left, unit_y}, unit_rc,
                           value.data() + space + 1);
  }
}
