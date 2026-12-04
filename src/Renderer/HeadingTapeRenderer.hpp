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
 * The centre mark is the current heading; a magenta bar on the line
 * marks the heading to hold so that the ground track points at the
 * active task point, corrected for the current wind (no allowance for
 * the drift while circling), pinned to the end of the line when
 * beyond it.  At the end of the line, on the side to turn to: how many
 * degrees to turn, and an arrow.  On course, the bar is green and the
 * figure goes away.  Nothing is drawn without a task.  Without a
 * compass, the current heading is estimated from the track and the
 * wind.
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
