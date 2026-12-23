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

#ifdef ENABLE_OPENGL
#include "LiteTileRenderer.hpp"
#include "ui/canvas/opengl/RoundLines.hpp"
#endif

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

#ifdef ENABLE_OPENGL

/** as thin as readable: it hides the landables below */
[[gnu::const]]
int
GetCapsuleHalfHeight() noexcept
{
  return Layout::Scale(5.5f);
}

/**
 * A white capsule like the buttons on the map.  The dark mark in the
 * middle is the track, the coloured knob is the task point, and the
 * band between them shows how far to turn.
 */
void
DrawCapsule(Canvas &canvas, const PixelPoint center, const int half_width,
            const double delta, const bool on_course,
            const Color task_color) noexcept
{
  const float s = Layout::Scale(1.f);
  const int half_height = GetCapsuleHalfHeight();

  const auto Capsule = [&](int grow, Color color) {
    FillLiteRoundRect(canvas,
                      {center.x - half_width - grow,
                       center.y - half_height - grow,
                       center.x + half_width + grow,
                       center.y + half_height + grow},
                      half_height + grow, color);
  };
  Capsule(int(Layout::ScaleFinePenWidth(1)), COLOR_BUTTON_BORDER);
  Capsule(0, COLOR_WHITE);

  /* the knob at the end stays inside the capsule */
  const float scale = (half_width - half_height) / float(SPAN_DEGREES);
  const auto P = [&](double degrees, float dy=0) {
    return FloatPoint2D(center.x + float(degrees) * scale,
                        center.y + dy * s);
  };

  RoundLines dots;
  for (int d = 2 * TICK_DEGREES; d < SPAN_DEGREES; d += 2 * TICK_DEGREES) {
    dots.AddDot(P(-d), 1.1f * s);
    dots.AddDot(P(d), 1.1f * s);
  }
  dots.Draw(Color(0x94, 0xa3, 0xb8));

  RoundLines knob, mark;
  mark.AddSegment(P(0, -3), P(0, 3), s);

  if (on_course) {
    knob.AddSegment(P(-2.5), P(2.5), 3.5f * s);
    knob.Draw(Color(0x16, 0xa3, 0x4a));
    mark.Draw(COLOR_TEXT);
    return;
  }

  const double pinned = std::clamp(delta, -double(SPAN_DEGREES),
                                   double(SPAN_DEGREES));

  /* its round end must not show on the other side of the mark */
  const auto knob_position = P(pinned);
  auto band_start = P(0);
  band_start.x += std::copysign(std::min(1.7f * s, std::fabs(knob_position.x -
                                                          band_start.x)),
                                float(pinned));

  RoundLines band;
  band.AddSegment(band_start, knob_position, 1.7f * s);
  band.Draw(task_color.WithAlpha(0x50));

  mark.Draw(COLOR_TEXT);

  if (std::fabs(delta) > SPAN_DEGREES) {
    /* the point is beyond the scale: an arrow tells to go on turning */
    const float side = delta > 0 ? 1 : -1;
    const auto tip = knob_position;
    const auto Q = [&](float x, float y) {
      return FloatPoint2D(tip.x + side * x * s, tip.y + y * s);
    };
    knob.AddSegment(Q(-1, -3), Q(2, 0), 1.3f * s);
    knob.AddSegment(Q(2, 0), Q(-1, 3), 1.3f * s);
  } else
    knob.AddDot(knob_position, 3.5f * s);
  knob.Draw(task_color);
}

#endif // ENABLE_OPENGL

} // anonymous namespace

void
HeadingTapeRenderer::Draw(Canvas &canvas, const MapLook &look,
                          const PixelRect &rc, const int center_x,
                          [[maybe_unused]] const int capsule_top,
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

  const long degrees = std::lround(delta);
  on_course = std::labs(degrees) <=
    (on_course ? OFF_COURSE_DEGREES : ON_COURSE_DEGREES);

#ifdef ENABLE_OPENGL
  if (HasColors() && !IsDithered()) {
    DrawCapsule(canvas,
                {center_x, capsule_top + GetCapsuleHalfHeight()},
                std::min(half_width, int(Layout::Scale(90))),
                delta, on_course, look.task.bearing_brush.GetColor());
    return;
  }
#endif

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
