// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct PixelRect;
struct MapLook;
struct NMEAInfo;
struct DerivedInfo;
class Canvas;

/**
 * A horizontal heading tape at the top of the map.  The centre mark
 * is the current ground track; a solid chevron marks the bearing to
 * the active waypoint and a translucent one the optimal cruise track.
 * A chevron beyond the end of the tape is pinned to that end.
 */
namespace HeadingTapeRenderer {

/**
 * @param rc the space the tape may use; it is drawn from the top
 * @param center_x the screen column of the centre mark, normally the
 * aircraft symbol
 */
void
Draw(Canvas &canvas, const MapLook &look, const PixelRect &rc,
     int center_x,
     const NMEAInfo &basic, const DerivedInfo &calculated) noexcept;

} // namespace HeadingTapeRenderer
