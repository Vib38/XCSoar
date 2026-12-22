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
    const auto P = [&](float y) {
      return FloatPoint2D(pos.x - y * float(sin) * s,
                          pos.y + y * float(cos) * s);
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
      const auto R = [&](float x, float y) {
        return FloatPoint2D(pos.x + (x * float(cos) - y * float(sin)) * s,
                            pos.y + (x * float(sin) + y * float(cos)) * s);
      };
      Stroke({R(-3, 6.5f), R(-3, -2.5f), R(3, 6.5f), R(3, -2.5f)}, 0.9f);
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
                   Color(0x6d, 0x28, 0xd9));
      break;

    case MapOrientation::WIND_UP:
      /* the wind blows from the top, in the blue of the wind arrow */
      Stroke({U(0, -6), U(0, 6)}, 1.1f);
      Stroke({U(-4, 2), U(0, 6), U(4, 2)}, 1.1f);
      symbol.Draw(Color(0x1d, 0x4e, 0xd8));
      break;
    }

    RoundLines north;
    north.AddSegment(P(-10), P(-12), 2.4f * s, .7f * s,
                     COLOR_WHITE, COLOR_WHITE);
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
