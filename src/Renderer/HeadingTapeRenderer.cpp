// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "HeadingTapeRenderer.hpp"
#include "TextInBox.hpp"
#include "Look/MapLook.hpp"
#include "NMEA/Info.hpp"
#include "NMEA/Derived.hpp"
#include "Formatter/AngleFormatter.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/dim/BulkPoint.hpp"
#include "Asset.hpp"
#include "util/Macros.hpp"

#ifdef ENABLE_OPENGL
#include "ui/canvas/opengl/Scope.hpp"
#endif

#include <algorithm>
#include <cmath>

namespace {

/** Degrees shown on each side of the centre mark */
constexpr int SPAN_DEGREES = 30;

/** The tape is not worth drawing below this half span */
constexpr int MIN_SPAN_DEGREES = 10;

/** Compass card labels, every 30 degrees */
constexpr const char *labels[] = {
  "N", "3", "6", "E", "12", "15", "S", "21", "24", "W", "30", "33",
};

struct Tape {
  int center_x;
  int pixels_per_degree;
  int span_degrees;
  double track_degrees;

  /** Screen column for a bearing, pinned to the ends of the tape */
  [[gnu::pure]]
  int ToX(Angle bearing) const noexcept {
    const double delta =
      (bearing - Angle::Degrees(track_degrees)).AsDelta().Degrees();
    const double pinned = std::clamp(delta, -double(span_degrees),
                                     double(span_degrees));
    return center_x + int(std::lround(pinned * pixels_per_degree));
  }
};

/**
 * Draw a line twice: a white halo, then the black line, so it reads
 * on dark and light terrain.  A dithered display gets no halo.
 */
void
DrawHaloLine(Canvas &canvas, PixelPoint a, PixelPoint b) noexcept
{
  if (!IsDithered()) {
    canvas.SelectWhitePen(Layout::ScalePenWidth(3));
    canvas.DrawLine(a, b);
  }

  canvas.SelectBlackPen(Layout::ScalePenWidth(1));
  canvas.DrawLine(a, b);
}

/** An upward chevron whose tip is at @p tip */
void
DrawChevron(Canvas &canvas, PixelPoint tip) noexcept
{
  const int half_width = Layout::Scale(7);
  const int height = Layout::Scale(9);
  const int notch = Layout::Scale(5);

  const BulkPixelPoint chevron[] = {
    {tip.x, tip.y},
    {tip.x + half_width, tip.y + height},
    {tip.x, tip.y + notch},
    {tip.x - half_width, tip.y + height},
  };

  canvas.DrawPolygon(chevron, ARRAY_SIZE(chevron));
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

  /* shrink the span to stay inside rc on both sides of the centre */
  const int room = std::min(center_x - rc.left, rc.right - center_x)
    - int(Layout::Scale(4));
  const int span_degrees = std::min(SPAN_DEGREES, room / pixels_per_degree);
  if (span_degrees < MIN_SPAN_DEGREES)
    return;

  const Tape tape{
    center_x, pixels_per_degree, span_degrees,
    basic.track.AsBearing().Degrees(),
  };

  canvas.Select(*look.overlay.overlay_font);
  const int font_height = canvas.GetFontHeight();

  /* the current track, above the centre mark */
  const auto track_text = FormatBearing(basic.track);
  const PixelSize track_size = canvas.CalcTextSize(track_text.c_str());
  RenderShadowedText(canvas, track_text.c_str(),
                     {center_x - int(track_size.width) / 2, rc.top},
                     false);

  const int baseline = rc.top + font_height + int(Layout::Scale(6));
  const int left = center_x - span_degrees * pixels_per_degree;
  const int right = center_x + span_degrees * pixels_per_degree;

  /* centre mark: a short stem down to the baseline */
  DrawHaloLine(canvas, {center_x, baseline - int(Layout::Scale(5))},
               {center_x, baseline});

  DrawHaloLine(canvas, {left, baseline}, {right, baseline});

  /* ticks every 5 degrees, longer every 10 and labelled every 30 */
  const int first =
    int(std::ceil((tape.track_degrees - span_degrees) / 5.)) * 5;
  const int last = int(std::floor(tape.track_degrees + span_degrees));
  const int label_top = baseline + int(Layout::Scale(10));

  for (int d = first; d <= last; d += 5) {
    const int bearing = ((d % 360) + 360) % 360;
    const int x = center_x +
      int(std::lround((d - tape.track_degrees) * pixels_per_degree));

    const unsigned length = bearing % 30 == 0
      ? Layout::Scale(9)
      : (bearing % 10 == 0 ? Layout::Scale(6) : Layout::Scale(3));

    DrawHaloLine(canvas, {x, baseline}, {x, baseline + int(length)});

    if (bearing % 30 == 0) {
      const char *label = labels[bearing / 30];
      const PixelSize size = canvas.CalcTextSize(label);
      RenderShadowedText(canvas, label,
                         {x - int(size.width) / 2, label_top}, false);
    }
  }

  /* chevrons below the labels; the waypoint chevron is drawn last so
     it stays visible when both point the same way */
  const int chevron_top = label_top + font_height + int(Layout::Scale(2));

  const TaskStats &task_stats = calculated.task_stats;
  if (!task_stats.task_valid)
    return;

  const GlideResult &solution = task_stats.current_leg.solution_remaining;
  if (solution.IsOk() && solution.vector.distance >= 0.01) {
    canvas.Select(look.task.best_cruise_track_pen);
    canvas.Select(look.task.best_cruise_track_brush);
#ifdef ENABLE_OPENGL
    const ScopeAlphaBlend alpha_blend;
#endif
    DrawChevron(canvas,
                {tape.ToX(solution.cruise_track_bearing), chevron_top});
  }

  const GeoVector &vector_remaining =
    task_stats.current_leg.vector_remaining;
  if (vector_remaining.IsValid() && vector_remaining.distance > 10) {
    canvas.Select(look.task.bearing_pen);
    canvas.Select(look.task.bearing_brush);
    DrawChevron(canvas, {tape.ToX(vector_remaining.bearing), chevron_top});
  }
}
