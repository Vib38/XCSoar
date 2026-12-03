// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct PixelRect;
struct MapLook;
struct NMEAInfo;
struct DerivedInfo;
class Canvas;

/**
 * A horizontal heading tape in a rounded box at the top of the map.
 * A magenta bar on the line marks the optimal cruise track (the
 * bearing to the waypoint when there is no glide solution) relative
 * to the current ground track at the centre mark; a bar beyond the
 * end of the tape is pinned to that end.  Above the centre mark: how
 * many degrees to turn, with an arrow on the side to turn to.  On
 * course, the bar is green and the figure goes away.  Nothing is
 * drawn without a task.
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
