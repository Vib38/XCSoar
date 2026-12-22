// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "HeadingTapeRenderer.hpp"
#include "Look/MapLook.hpp"
#include "NMEA/Info.hpp"
#include "NMEA/Derived.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/canvas/Brush.hpp"
#include "ui/canvas/Pen.hpp"
#include "Look/Colors.hpp"
#include "Asset.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

/** Degrees shown on each side of the centre mark */
constexpr int SPAN_DEGREES = 30;

/** The scale is not worth drawing below this many pixels per degree */
constexpr double MIN_PIXELS_PER_DEGREE = 1.5;

/**
 * The track is on course within this many degrees of the bearing,
 * and stays on course until it is more than #OFF_COURSE_DEGREES
 * away, so the green mark does not flicker in turbulent air.
 */
constexpr long ON_COURSE_DEGREES = 3;
constexpr long OFF_COURSE_DEGREES = 5;

/** Graduations every this many degrees */
constexpr int TICK_DEGREES = 5;

/**
 * A rectangle hanging from @p top, with a white outline so that it
 * stays visible on any terrain colour.
 */
void
DrawHangingMark(Canvas &canvas, int x, int top, int half_width,
                int height, Color color) noexcept
{
  const int outline = std::max(1u, Layout::Scale(1u));
  if (!IsDithered())
    canvas.DrawFilledRectangle({x - half_width - outline, top,
                                x + half_width + 1 + outline,
                                top + height + outline},
                               COLOR_WHITE);
  canvas.DrawFilledRectangle({x - half_width, top,
                              x + half_width + 1, top + height},
                             color);
}

} // anonymous namespace

void
HeadingTapeRenderer::Draw(Canvas &canvas, const MapLook &look,
                          const PixelRect &rc, const int center_x,
                          const NMEAInfo &basic,
                          const DerivedInfo &calculated,
                          bool &on_course) noexcept
{
  const TaskStats &task_stats = calculated.task_stats;
  const GeoVector &vector_remaining =
    task_stats.current_leg.vector_remaining;
  if (!basic.track_available || !task_stats.task_valid ||
      !vector_remaining.IsValid() || vector_remaining.distance <= 10)
    return;

  /* the same value as the "Bearing Diff" InfoBox: the ground track
     already includes the drift, so zero means the track points at
     the task point */
  const double delta =
    (vector_remaining.bearing - basic.track).AsDelta().Degrees();

  /* the scale spans the whole width available, symmetric around the
     aircraft */
  const int half_width =
    std::min(center_x - rc.left, rc.right - center_x)
    - int(Layout::Scale(4));
  const double pixels_per_degree = double(half_width) / SPAN_DEGREES;
  if (pixels_per_degree < MIN_PIXELS_PER_DEGREE)
    return;

  const int top = rc.top;
  const int half_tick = std::max(1u, Layout::Scale(1u)) / 2;
  const int tick = Layout::Scale(5);
  const Color tick_color = IsDithered() ? COLOR_BLACK : COLOR_TEXT_SECONDARY;

  for (int d = TICK_DEGREES; d <= SPAN_DEGREES; d += TICK_DEGREES) {
    const int dx = int(std::lround(d * pixels_per_degree));
    DrawHangingMark(canvas, center_x - dx, top, half_tick, tick,
                    tick_color);
    DrawHangingMark(canvas, center_x + dx, top, half_tick, tick,
                    tick_color);
  }

  /* the centre is the current track */
  DrawHangingMark(canvas, center_x, top, half_tick + 1,
                  Layout::Scale(8), COLOR_TEXT);

  const long degrees = std::lround(delta);
  on_course = std::labs(degrees) <=
    (on_course ? OFF_COURSE_DEGREES : ON_COURSE_DEGREES);

  /* the direction of the task point, pinned to the end of the scale
     when beyond it */
  const double pinned = std::clamp(delta, -double(SPAN_DEGREES),
                                   double(SPAN_DEGREES));
  const int x = on_course
    ? center_x
    : center_x + int(std::lround(pinned * pixels_per_degree));

  const int half_bar = std::max(2u, Layout::Scale(2u));
  const int bar = Layout::Scale(12);
  const Color bar_color = IsDithered()
    ? COLOR_BLACK
    : (on_course ? Color(0x16, 0xa3, 0x4a) : look.task.bearing_brush.GetColor());
  DrawHangingMark(canvas, x, top, half_bar, bar, bar_color);
}
