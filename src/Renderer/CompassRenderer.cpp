// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "CompassRenderer.hpp"
#include "Look/MapLook.hpp"
#include "MapSettings.hpp"
#include "ui/canvas/Canvas.hpp"
#include "Screen/Layout.hpp"
#include "Math/Angle.hpp"
#include "Math/Screen.hpp"
#include "util/Macros.hpp"

#include <initializer_list>

#ifdef ENABLE_OPENGL
#include "ui/canvas/opengl/Scope.hpp"
#include "ui/canvas/opengl/RoundLines.hpp"
#include "LiteTileRenderer.hpp"
#include "Asset.hpp"
#include "Look/Colors.hpp"
#include "ui/dim/Rect.hpp"
#endif

PixelPoint
CompassRenderer::GetPosition(const PixelRect rc) noexcept
{
  return {rc.right - int(GetCenterInset()),
          int(GetCenterInset()) + rc.top};
}

void
CompassRenderer::Draw(Canvas &canvas, const Angle screen_angle,
                      const PixelRect rc) noexcept
{
  Draw(canvas, screen_angle, GetPosition(rc));
}

unsigned
CompassRenderer::GetCenterInset() noexcept
{
  return Layout::Scale(19);
}

unsigned
CompassRenderer::GetGlyphRadius() noexcept
{
  return Layout::Scale(13);
}

void
CompassRenderer::Draw(Canvas &canvas, const Angle screen_angle,
                      const PixelPoint pos) noexcept
{
#ifdef ENABLE_OPENGL
  if (HasColors() && !IsDithered()) {
    /* a white badge: the symbol in the middle is what is at the top of
       the map, and the red mark on the rim is the north */
    const int radius = Layout::Scale(14);
    const auto Badge = [&](int r, Color color) {
      FillLiteRoundRect(canvas, {pos.x - r, pos.y - r, pos.x + r, pos.y + r},
                        r, color);
    };
    Badge(radius + int(Layout::ScaleFinePenWidth(1)),
          Color(0xcb, 0xd5, 0xe1));
    Badge(radius, COLOR_WHITE);

    const float s = Layout::Scale(1.f);
    const auto [sin, cos] = (-screen_angle).SinCos();
    /* turns with the map */
    const auto R = [&](float x, float y) {
      return FloatPoint2D(pos.x + (x * float(cos) - y * float(sin)) * s,
                          pos.y + (x * float(sin) + y * float(cos)) * s);
    };

    /* the symbol does not turn with the map, except the "N" */
    const auto U = [&](float x, float y) {
      return FloatPoint2D(pos.x + x * s, pos.y + y * s);
    };

    const Color dark = COLOR_TEXT;
    RoundLines symbol;
    const auto Stroke = [&](std::initializer_list<FloatPoint2D> points,
                            float radius) {
      for (auto i = points.begin(); i + 1 != points.end(); ++i)
        symbol.AddSegment(i[0], i[1], radius * s);
    };

    switch (orientation.value_or(MapOrientation::NORTH_UP)) {
    case MapOrientation::NORTH_UP: {
      Stroke({R(-3.2f, 5), R(-3.2f, -5), R(3.2f, 5), R(3.2f, -5)}, 1);
      symbol.Draw(dark);
      break;
    }

    case MapOrientation::TRACK_UP:
      /* the arrow head of a navigation app: where I fly to */
      Stroke({U(0, -6), U(4.8f, 6), U(0, 3), U(-4.8f, 6), U(0, -6)}, 0.9f);
      Stroke({U(0, -4), U(2.4f, 3), U(0, 1.5f), U(-2.4f, 3), U(0, -4)},
             1.4f);
      Stroke({U(0, -4), U(0, 1.5f)}, 1.4f);
      symbol.Draw(dark);
      break;

    case MapOrientation::HEADING_UP:
      DrawLiteIcon(canvas, LiteIcon::GLIDER, pos, Layout::Scale(15), dark);
      break;

    case MapOrientation::TARGET_UP:
      DrawLiteIcon(canvas, LiteIcon::LANDABLE, pos, Layout::Scale(14),
                   COLOR_MAGENTA);
      break;

    case MapOrientation::WIND_UP:
      /* the wind blows from the top, in the blue of the wind arrow */
      Stroke({U(0, -6), U(0, 6)}, 1.1f);
      Stroke({U(-4, 2), U(0, 6), U(4, 2)}, 1.1f);
      symbol.Draw(Color(0x1d, 0x4e, 0xd8));
      break;
    }

    /* an arrow head on the rim which points to the north, clear of the
       symbol */
    const auto ArrowHead = [&](RoundLines &lines, float grow) {
      const auto tip = R(0, -16), left = R(-3.2f, -11.4f),
        right = R(3.2f, -11.4f);
      lines.AddSegment(tip, left, (.6f + grow) * s);
      lines.AddSegment(left, right, (.6f + grow) * s);
      lines.AddSegment(right, tip, (.6f + grow) * s);
      /* fill it */
      lines.AddSegment(R(0, -14.3f), R(0, -12.8f), 1.2f * s);
      lines.AddSegment(R(-1.6f, -12.2f), R(1.6f, -12.2f), s);
    };

    RoundLines outline;
    ArrowHead(outline, .8f);
    outline.Draw(COLOR_WHITE);

    RoundLines north;
    ArrowHead(north, 0);
    north.Draw(Color(0xe1, 0x1d, 0x48));
    return;
  }
#endif

  BulkPixelPoint arrow[] = { { 0, -13 }, { -6, 10 }, { 0, 4 }, { 6, 10 } };

  canvas.Select(look.compass_pen);
  canvas.Select(look.compass_brush);

#ifdef ENABLE_OPENGL
  const ScopeAlphaBlend alpha_blend;
#endif

  // North arrow
  PolygonRotateShift({arrow, ARRAY_SIZE(arrow)}, pos, -screen_angle,
                     Layout::Scale(100U));
  canvas.DrawPolygon(arrow, ARRAY_SIZE(arrow));

  canvas.Select(look.compass_triangle_pen);
  canvas.Select(look.compass_triangle_brush);

  BulkPixelPoint black_triangle[] = { { 0, -13 }, { 6, 10}, { 0, 4} };
  PolygonRotateShift(black_triangle, pos, -screen_angle,
                     Layout::Scale(100U));
  canvas.DrawPolygon(black_triangle, ARRAY_SIZE(black_triangle));
}
