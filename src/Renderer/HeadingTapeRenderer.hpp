// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct PixelRect;
struct MapLook;
struct NMEAInfo;
struct DerivedInfo;
class Canvas;

/**
 * A heading tape in a slim opaque box hanging from the top of the map.
 * A magenta bar on the line marks the optimal cruise track (the
 * bearing to the waypoint when there is no glide solution) relative
 * to the current ground track at the centre mark; a bar beyond the
 * end of the line is pinned to that end.  At the end of the line, on
 * the side to turn to: how many degrees to turn, and an arrow.  On
 * course, the bar is green and the figure goes away.  Nothing is
 * drawn without a task.  Light grey box, graduations every 5 degrees.
 */
namespace HeadingTapeRenderer {

/**
 * @param rc the space the tape may use; it is drawn from the top
 * @param center_x the screen column of the centre mark, normally the
 * aircraft symbol
 * @param on_course whether the track was on course on the last
 * frame; updated, for the hysteresis between on and off course
 */
void
Draw(Canvas &canvas, const MapLook &look, const PixelRect &rc,
     int center_x,
     const NMEAInfo &basic, const DerivedInfo &calculated,
     bool &on_course) noexcept;

} // namespace HeadingTapeRenderer
