// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "CompassRenderer.hpp"
#include "Look/MapLook.hpp"
#include "ui/canvas/Canvas.hpp"
#include "Screen/Layout.hpp"
#include "Math/Angle.hpp"
#include "Math/Screen.hpp"
#include "util/Macros.hpp"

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
    /* a white badge with a needle: red points north, grey south */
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

    RoundLines north, south;
    south.AddSegment(P(1), P(9), 2.8f * s, .5f * s, COLOR_WHITE, COLOR_WHITE);
    north.AddSegment(P(-1), P(-9), 2.8f * s, .5f * s, COLOR_WHITE, COLOR_WHITE);
    south.Draw(Color(0x94, 0xa3, 0xb8));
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
