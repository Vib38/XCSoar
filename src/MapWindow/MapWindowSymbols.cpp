// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "MapWindow.hpp"
#include "MapHudLayout.hpp"
#include "Look/MapLook.hpp"
#include "Screen/Layout.hpp"
#include "Renderer/CompassRenderer.hpp"
#include "Renderer/HeadingTapeRenderer.hpp"
#include "Renderer/TrackLineRenderer.hpp"
#include "Renderer/TurnBackMarkerRenderer.hpp"
#include "Renderer/WindArrowRenderer.hpp"

#include <algorithm>

void
MapWindow::DrawWind(Canvas &canvas, const PixelPoint &Start,
                    const PixelRect &rc) const noexcept
{
  if (IsPanning())
    return;

  WindArrowRenderer wind_arrow_renderer(look.wind);
  wind_arrow_renderer.Draw(canvas, render_projection.GetScreenAngle(),
                           Start, rc, Calculated(), Basic(),
                           GetMapSettings());
}

void
MapWindow::DrawCompass(Canvas &canvas, const PixelRect &rc) const noexcept
{
  if (!compass_visible)
    return;

  const auto layout = MapHudLayout::Build(rc, top_right_margin, 0,
                                          CompassRenderer::GetSlotHeight(),
                                          0);

  CompassRenderer compass_renderer(look);
  compass_renderer.orientation = shown_orientation;
  compass_renderer.Draw(canvas, render_projection.GetScreenAngle(),
                        layout.top_right);
}

void
MapWindow::DrawHeadingTape(Canvas &canvas, const PixelRect &rc,
                           const PixelPoint aircraft_pos) const noexcept
{
  /* cruise navigation only */
  if (!GetMapSettings().heading_tape_enabled || IsPanning() ||
      Calculated().circling)
    return;

  const auto layout = MapHudLayout::Build(rc, top_right_margin, 0,
                                          CompassRenderer::GetSlotHeight(),
                                          0);

  /* keep the tape clear of the north arrow; it hangs from the top
     edge of the HUD, without the padding, and never above the safe
     area, where a camera cutout could hide it */
  PixelRect tape_rc = layout.top_right;
  tape_rc.top = std::max(rc.top, int(safe_area_top));
  if (compass_visible)
    tape_rc.right -= 2 * int(CompassRenderer::GetCenterInset());

  /* level with the north arrow, unless the camera is there */
  int capsule_top = CompassRenderer::GetPosition(layout.top_right).y -
    int(CompassRenderer::GetGlyphRadius());
  if (safe_area_top > 0)
    capsule_top = std::max(capsule_top, int(safe_area_top) +
                           int(Layout::GetTextPadding()));

  HeadingTapeRenderer::Draw(canvas, look, tape_rc, aircraft_pos.x,
                            capsule_top,
                            Basic(), Calculated(),
                            heading_tape_on_course);
}

void
MapWindow::DrawTrackBearing(Canvas &canvas, const PixelPoint aircraft_pos,
                            bool circling) const noexcept
{
  if (!Basic().location_available)
    return;

  bool wind_relative = GetMapSettings().trail.wind_drift_enabled && circling;

  TrackLineRenderer track_line_renderer(look);
  track_line_renderer.Draw(canvas, render_projection,
                           aircraft_pos, Basic(), Calculated(), GetMapSettings(),
                           wind_relative);
}

void
MapWindow::DrawTurnBackMarker(Canvas &canvas) const noexcept
{
  if (!IsNearSelf() || !Basic().location_available || !Basic().track_available)
    return;

  // Only draw when we're not circling
  if (Calculated().circling)
    return;

  turn_back_marker_renderer.Draw(canvas, render_projection,
                                 Basic(), Calculated(),
                                 GetComputerSettings());
}
