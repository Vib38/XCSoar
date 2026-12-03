// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "HeadingTapeRenderer.hpp"
#include "TextInBox.hpp"
#include "Look/MapLook.hpp"
#include "NMEA/Info.hpp"
#include "NMEA/Derived.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/dim/BulkPoint.hpp"
#include "Look/Colors.hpp"
#include "Asset.hpp"
#include "util/Macros.hpp"
#include "util/StringFormat.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace {

/** Degrees shown on each side of the centre mark */
constexpr int SPAN_DEGREES = 20;

/** The tape is not worth drawing below this half span */
constexpr int MIN_SPAN_DEGREES = 10;

/** Within this many degrees of the target, the track is on course */
constexpr long ON_COURSE_DEGREES = 2;

void
DrawLine(Canvas &canvas, PixelPoint a, PixelPoint b) noexcept
{
  canvas.SelectBlackPen(Layout::ScalePenWidth(1));
  canvas.DrawLine(a, b);
}

/** A filled triangle pointing left or right, its tip at @p tip */
void
DrawTurnArrow(Canvas &canvas, PixelPoint tip, bool right) noexcept
{
  const int length = Layout::Scale(8);
  const int half_height = Layout::Scale(5);
  const int back = right ? tip.x - length : tip.x + length;

  const BulkPixelPoint arrow[] = {
    {tip.x, tip.y},
    {back, tip.y - half_height},
    {back, tip.y + half_height},
  };

  canvas.SelectNullPen();
  canvas.SelectBlackBrush();
  canvas.DrawPolygon(arrow, ARRAY_SIZE(arrow));
}

/**
 * The track to fly: the optimal cruise track, or the bearing to the
 * waypoint when there is no glide solution.
 */
[[gnu::pure]]
std::optional<Angle>
GetTargetTrack(const DerivedInfo &calculated) noexcept
{
  const TaskStats &task_stats = calculated.task_stats;
  if (!task_stats.task_valid)
    return std::nullopt;

  const GlideResult &solution = task_stats.current_leg.solution_remaining;
  if (solution.IsOk() && solution.vector.distance >= 0.01)
    return solution.cruise_track_bearing;

  const GeoVector &vector_remaining =
    task_stats.current_leg.vector_remaining;
  if (vector_remaining.IsValid() && vector_remaining.distance > 10)
    return vector_remaining.bearing;

  return std::nullopt;
}

} // anonymous namespace

void
HeadingTapeRenderer::Draw(Canvas &canvas, const MapLook &look,
                          const PixelRect &rc, const int center_x,
                          const NMEAInfo &basic,
                          const DerivedInfo &calculated) noexcept
{
  if (!basic.track_available)
    return;

  const int pixels_per_degree = std::max(1u, Layout::Scale(4u));
  const int pad_x = Layout::Scale(8);
  const int pad_y = Layout::Scale(3);

  /* shrink the span to keep the box inside rc on both sides of the
     centre */
  const int room = std::min(center_x - rc.left, rc.right - center_x)
    - pad_x - int(Layout::Scale(4));
  const int span_degrees = std::min(SPAN_DEGREES, room / pixels_per_degree);
  if (span_degrees < MIN_SPAN_DEGREES)
    return;

  const auto target = GetTargetTrack(calculated);
  if (!target)
    return;

  /* a target beyond the end of the tape stays at that end */
  const double delta = (*target - basic.track).AsDelta().Degrees();
  const double pinned = std::clamp(delta, -double(span_degrees),
                                   double(span_degrees));
  const int x = center_x + int(std::lround(pinned * pixels_per_degree));

  const long degrees = std::lround(delta);
  const bool on_course = std::labs(degrees) <= ON_COURSE_DEGREES;

  canvas.Select(*look.overlay.overlay_font);
  const int font_height = canvas.GetFontHeight();

  /* layout, top down: text row, then the line with the bar across it */
  const int bar = Layout::Scale(7);
  const int half_width = span_degrees * pixels_per_degree;
  const int text_top = rc.top + int(Layout::Scale(4)) + pad_y;
  const int baseline = text_top + font_height + int(Layout::Scale(2)) + bar;

  const PixelRect box{center_x - half_width - pad_x, text_top - pad_y,
                      center_x + half_width + pad_x + 1,
                      baseline + bar + pad_y + 1};
  DrawRoundedLabel(canvas, box);

  DrawLine(canvas, {center_x - half_width, baseline},
           {center_x + half_width, baseline});

  const int mark = Layout::Scale(4);
  DrawLine(canvas, {center_x, baseline - mark}, {center_x, baseline + mark});

  const int half_bar = Layout::Scale(2);
  const PixelRect bar_rc{x - half_bar, baseline - bar,
                         x + half_bar + 1, baseline + bar + 1};
  if (on_course) {
    canvas.DrawFilledRectangle(bar_rc, IsDithered()
                               ? COLOR_BLACK : COLOR_LIGHT_GREEN);
    return;
  }

  canvas.DrawFilledRectangle(bar_rc, look.task.bearing_brush);

  /* above the centre mark: how far to turn, and an arrow on the side
     to turn to */
  char turn_text[16];
  StringFormat(turn_text, sizeof(turn_text), "%ld°", std::labs(degrees));
  const int text_width = canvas.CalcTextSize(turn_text).width;
  canvas.SetTextColor(COLOR_BLACK);
  canvas.SetBackgroundTransparent();
  canvas.DrawText({center_x - text_width / 2, text_top}, turn_text);

  const bool right = degrees > 0;
  const int gap = Layout::Scale(4);
  const int arrow_length = Layout::Scale(8);
  const int tip_x = right
    ? center_x + text_width / 2 + gap + arrow_length
    : center_x - text_width / 2 - gap - arrow_length;
  DrawTurnArrow(canvas, {tip_x, text_top + font_height / 2}, right);
}
