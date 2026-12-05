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
#include "ui/dim/BulkPoint.hpp"
#include "Look/Colors.hpp"
#include "Asset.hpp"
#include "util/Macros.hpp"
#include "util/StringFormat.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>

namespace {

/** Degrees shown on each side of the centre mark */
constexpr int SPAN_DEGREES = 30;

/** The tape is not worth drawing below this scale */
constexpr double MIN_PIXELS_PER_DEGREE = 1.5;

/**
 * The heading is on course within this many degrees of the
 * target, and stays on course until it is more than
 * #OFF_COURSE_DEGREES away, so the green mark does not flicker in
 * turbulent air.
 */
constexpr long ON_COURSE_DEGREES = 3;
constexpr long OFF_COURSE_DEGREES = 5;

/** Graduations every this many degrees */
constexpr int TICK_DEGREES = 5;

/** The fill of the box: the colour of the InfoBox captions */
constexpr Color BOX_COLOR{0xe0, 0xe0, 0xe0};

/** The widest turn figure, to size the box once for all values */
constexpr const char *WIDEST_TURN_TEXT = "180°";

void
DrawLine(Canvas &canvas, PixelPoint a, PixelPoint b) noexcept
{
  canvas.SelectBlackPen(Layout::ScalePenWidth(1));
  canvas.DrawLine(a, b);
}

/** A small filled triangle pointing left or right, its tip at @p tip */
void
DrawTurnArrow(Canvas &canvas, PixelPoint tip, bool right) noexcept
{
  const int length = Layout::Scale(6);
  const int half_height = Layout::Scale(4);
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
 * The heading to hold so that the ground track points at the active
 * task point: its bearing, corrected for the current wind at the
 * current true airspeed (measured, or estimated by XCSoar).
 */
[[gnu::pure]]
std::optional<Angle>
GetTargetHeading(const NMEAInfo &basic,
                 const DerivedInfo &calculated) noexcept
{
  const TaskStats &task_stats = calculated.task_stats;
  if (!task_stats.task_valid)
    return std::nullopt;

  const GeoVector &vector_remaining =
    task_stats.current_leg.vector_remaining;
  if (!vector_remaining.IsValid() || vector_remaining.distance < 10)
    return std::nullopt;

  const Angle bearing = vector_remaining.bearing;
  const SpeedVector wind = calculated.GetWindOrZero();
  if (wind.norm <= 0)
    return bearing;

  if (!basic.airspeed_available || basic.true_airspeed <= 0)
    return std::nullopt;

  /* the wind triangle; no heading can hold the track in a wind
     faster than the glider */
  const double sin_correction =
    (wind.bearing - bearing).sin() * wind.norm / basic.true_airspeed;
  if (std::fabs(sin_correction) >= 1)
    return std::nullopt;

  return bearing + Angle::asin(sin_correction);
}

} // anonymous namespace

void
HeadingTapeRenderer::Draw(Canvas &canvas, const MapLook &look,
                          const PixelRect &rc, const int center_x,
                          const NMEAInfo &basic,
                          const DerivedInfo &calculated,
                          bool &on_course) noexcept
{
  if (!basic.attitude.heading_available)
    return;

  const auto target = GetTargetHeading(basic, calculated);
  if (!target)
    return;

  canvas.Select(*look.overlay.overlay_font);
  const int font_height = canvas.GetFontHeight();

  const int pad_x = Layout::Scale(6);
  const int pad_y = Layout::Scale(1);
  const int gap = Layout::Scale(4);
  const int arrow_length = Layout::Scale(6);
  const int bar = Layout::Scale(5);
  const int nominal_scale = Layout::Scale(3);

  /* one row when the line fits at full scale with room on both sides
     for the turn figure and arrow, so the box does not change size
     when the turn changes side; otherwise (narrow portrait screens)
     the figure goes below the line, which then uses the whole width */
  const int room = std::min(center_x - rc.left, rc.right - center_x)
    - pad_x;
  const int side = gap + int(canvas.CalcTextSize(WIDEST_TURN_TEXT).width)
    + gap + arrow_length;
  const bool one_row = room - side >= SPAN_DEGREES * nominal_scale;

  /* the line always covers SPAN_DEGREES each side; on a narrow
     screen the scale shrinks to keep the box inside rc */
  const double pixels_per_degree = one_row
    ? double(nominal_scale)
    : std::min(double(nominal_scale), double(room) / SPAN_DEGREES);
  if (pixels_per_degree < MIN_PIXELS_PER_DEGREE)
    return;

  const int half_width = int(std::lround(SPAN_DEGREES * pixels_per_degree));
  const int half_box = half_width + (one_row ? side : 0) + pad_x;

  int baseline, text_y, row_bottom;
  if (one_row) {
    text_y = rc.top + pad_y;
    row_bottom = rc.top + font_height + 2 * pad_y;
    baseline = (rc.top + row_bottom) / 2;
  } else {
    baseline = rc.top + pad_y + bar + int(Layout::Scale(1));
    text_y = baseline + bar + int(Layout::Scale(1));
    row_bottom = text_y + font_height + pad_y;
  }

  /* opaque, flush with the top edge: the box starts above rc so only
     its lower corners are rounded; a thin grey outline instead of a
     shadow */
  const int corner = Layout::VptScale(8);
  canvas.Select(Pen(1, IsDithered() ? COLOR_BLACK : COLOR_GRAY));
  canvas.Select(Brush(IsDithered() ? COLOR_WHITE : BOX_COLOR));
  canvas.DrawRoundRectangle({center_x - half_box, rc.top - corner,
                             center_x + half_box + 1, row_bottom + 1},
                            PixelSize{unsigned(corner)});

  DrawLine(canvas, {center_x - half_width, baseline},
           {center_x + half_width, baseline});

  /* graduations below the line, every 5 degrees */
  const int tick = Layout::Scale(2);
  for (int d = TICK_DEGREES; d <= SPAN_DEGREES; d += TICK_DEGREES) {
    const int dx = int(std::lround(d * pixels_per_degree));
    DrawLine(canvas, {center_x - dx, baseline},
             {center_x - dx, baseline + tick});
    DrawLine(canvas, {center_x + dx, baseline},
             {center_x + dx, baseline + tick});
  }

  /* a target beyond the end of the tape stays at that end */
  const double delta =
    (*target - basic.attitude.heading).AsDelta().Degrees();
  const double pinned = std::clamp(delta, -double(SPAN_DEGREES),
                                   double(SPAN_DEGREES));
  const int x = center_x + int(std::lround(pinned * pixels_per_degree));

  const long degrees = std::lround(delta);
  on_course = std::labs(degrees) <=
    (on_course ? OFF_COURSE_DEGREES : ON_COURSE_DEGREES);

  const int mark = Layout::Scale(3);
  const int half_bar = std::max(1u, Layout::Scale(1u));

  if (on_course) {
    /* the bar sits on the centre mark: draw them as one thicker
       green mark */
    const Color green = IsDithered() ? COLOR_BLACK : COLOR_LIGHT_GREEN;
    canvas.DrawFilledRectangle({center_x - 2 * half_bar, baseline - bar,
                                center_x + 2 * half_bar + 1,
                                baseline + bar + 1},
                               green);
    return;
  }

  DrawLine(canvas, {center_x, baseline - mark}, {center_x, baseline + mark});
  canvas.DrawFilledRectangle({x - half_bar, baseline - bar,
                              x + half_bar + 1, baseline + bar + 1},
                             look.task.bearing_brush);

  /* how far to turn, and an arrow pointing that way: beyond the end
     of the line on the side to turn to, or centred below it */
  char turn_text[16];
  StringFormat(turn_text, sizeof(turn_text), "%ld°", std::labs(degrees));
  const int text_width = canvas.CalcTextSize(turn_text).width;
  const bool right = degrees > 0;

  int text_x;
  if (one_row)
    text_x = right
      ? center_x + half_width + gap
      : center_x - half_width - gap - text_width;
  else
    /* centre the figure and its arrow together */
    text_x = right
      ? center_x - (text_width + gap + arrow_length) / 2
      : center_x - (text_width + gap + arrow_length) / 2
        + gap + arrow_length;

  canvas.SetTextColor(COLOR_BLACK);
  canvas.SetBackgroundTransparent();
  canvas.DrawText({text_x, text_y}, turn_text);

  const int arrow_y = text_y + font_height / 2;
  if (right)
    DrawTurnArrow(canvas,
                  {text_x + text_width + gap + arrow_length, arrow_y},
                  true);
  else
    DrawTurnArrow(canvas, {text_x - gap - arrow_length, arrow_y}, false);
}
