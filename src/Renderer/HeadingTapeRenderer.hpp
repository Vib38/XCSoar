// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct PixelRect;
struct MapLook;
struct NMEAInfo;
struct DerivedInfo;
class Canvas;

/**
 * A horizontal heading tape at the top of the map.  The figure above
 * the centre mark is the current ground track; a magenta bar on the
 * line marks the optimal cruise track (the bearing to the waypoint
 * when there is no glide solution).  A bar beyond the end of the tape
 * is pinned to that end.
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
