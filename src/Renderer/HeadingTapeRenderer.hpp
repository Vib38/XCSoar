// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct PixelRect;
struct MapLook;
struct NMEAInfo;
struct DerivedInfo;
class Canvas;

/**
 * A scale at the top of the map, in the style of the Condor PDA: a
 * capsule next to the north arrow, or graduations hanging from the top
 * edge on displays without colours.  The centre mark is the current ground
 * track; a magenta bar marks the direction of the active task point
 * (the "Bearing Diff" value), pinned to the end of the scale when
 * beyond it, green when on course.  Since the ground track includes
 * the drift, holding the bar in the centre holds the wind-corrected
 * heading.  Nothing is drawn without a task or a track.
 */
namespace HeadingTapeRenderer {

/**
 * @param rc the space the scale may use; it hangs from the top
 * @param center_x the screen column of the centre mark, normally the
 * aircraft symbol
 * @param capsule_top the top edge of the capsule, level with the one
 * of the north arrow
 * @param on_course whether the track was on course on the last
 * frame; updated, for the hysteresis between on and off course
 */
void
Draw(Canvas &canvas, const MapLook &look, const PixelRect &rc,
     int center_x, int capsule_top,
     const NMEAInfo &basic, const DerivedInfo &calculated,
     bool &on_course) noexcept;

} // namespace HeadingTapeRenderer
