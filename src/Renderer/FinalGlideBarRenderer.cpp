// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "FinalGlideBarRenderer.hpp"
#include "TextInBox.hpp"
#include "ui/canvas/Canvas.hpp"
#include "Screen/Layout.hpp"
#include "NMEA/Derived.hpp"
#include "Look/FinalGlideBarLook.hpp"
#include "Formatter/UserUnits.hpp"

#include <algorithm>
#include <cmath>


/** The altitude difference shown by a full bar, in metres. */
static constexpr double FULL_BAR_ALTITUDE = 468;

/**
 * The length of the bar for an altitude difference, in pixels;
 * negative below the reference line.
 */
[[gnu::const]]
static int
BarLength(double altitude_difference, int max_length) noexcept
{
  const double ratio =
    std::clamp(altitude_difference / FULL_BAR_ALTITUDE, -1., 1.);
  return int(std::lround(ratio * max_length));
}

/**
 * The bar from the reference line at \a y0, up when \a length is
 * positive, down otherwise.
 */
[[gnu::const]]
static PixelRect
BarRect(int cx, int y0, int length, unsigned width) noexcept
{
  const int left = cx - int(width / 2);
  const int right = left + int(width);
  return length >= 0
    ? PixelRect{left, y0 - length, right, y0}
    : PixelRect{left, y0, right, y0 - length};
}

void
FinalGlideBarRenderer::Draw(Canvas &canvas, const PixelRect &rc,
                            const DerivedInfo &calculated,
                            const GlideSettings &glide_settings,
                            const bool final_glide_bar_mc0_enabled,
                            const int bottom_limit) const
{
  const TaskStats &task_stats = calculated.task_stats;
  const ElementStat &total = task_stats.total;
  const GlideResult &solution = total.solution_remaining;
  const GlideResult &solution_mc0 = total.solution_mc0;

  if (!task_stats.task_valid || !solution.IsOk() || !solution_mc0.IsDefined())
    return;

  const double altitude_difference =
    solution.SelectAltitudeDifference(glide_settings);
  const double altitude_difference0 =
    solution_mc0.SelectAltitudeDifference(glide_settings);

  /* a slim column along the right edge, on the map without a box: the
     reference line in the middle, the bar up (above final glide) or
     down (below), the value at its tip */
  const unsigned column_width = Layout::Scale(24u);
  const unsigned bar_width = Layout::Scale(10u);
  const unsigned line_width = Layout::Scale(18u);
  const unsigned line_height = std::max(2u, Layout::ScalePenWidth(2));
  const int cx = rc.right - int(column_width / 2);

  /* the bar and its value must stay above the zoom buttons */
  const int value_height = int(look.font->GetHeight()) + 2 * Layout::Scale(2);
  const int available = (bottom_limit - rc.top) / 2 - value_height;
  if (available < Layout::Scale(10))
    /* no room for a bar that says something */
    return;

  const int max_length = std::clamp(available, 1,
                                    std::max(int(rc.GetHeight() * 23 / 100), 1));
  const int y0 = std::min((rc.top + rc.bottom) / 2,
                          bottom_limit - max_length - value_height);

  const int length = BarLength(altitude_difference, max_length);

  const Brush &brush = altitude_difference > 0
    ? look.brush_above
    : (calculated.common_stats.landable_reachable
       ? look.brush_below_landable
       : look.brush_below);

  canvas.SelectNullPen();

  /* the bar at MacCready 0, lighter, behind the current one */
  if (final_glide_bar_mc0_enabled &&
      altitude_difference0 != altitude_difference) {
    const Brush &brush0 = altitude_difference0 > 0
      ? look.brush_above_mc0
      : (calculated.common_stats.landable_reachable
         ? look.brush_below_landable_mc0
         : look.brush_below_mc0);
    canvas.DrawFilledRectangle(BarRect(cx, y0,
                                       BarLength(altitude_difference0,
                                                 max_length),
                                       bar_width),
                               brush0);
  }

  if (length != 0)
    canvas.DrawFilledRectangle(BarRect(cx, y0, length, bar_width), brush);

  /* the reference line: final glide exactly */
  canvas.DrawFilledRectangle(PixelRect{PixelPoint{cx - int(line_width / 2),
                                                  y0 - int(line_height / 2)},
                                       PixelSize{line_width, line_height}},
                             COLOR_BLACK);

  /* a cross on the bar if the goal cannot be reached at the current
     MacCready, or if terrain is in the way although above final
     glide: never shown by the colour alone */
  int cross_sign = 0;
  if (!total.IsAchievable())
    cross_sign = 1;
  if (calculated.terrain_warning_location.IsValid() &&
      altitude_difference > 0)
    cross_sign = -1;

  if (cross_sign != 0) {
    const int cy = y0 + cross_sign * Layout::Scale(10);
    look.cross_icon.Draw(canvas, {cx, cy}, Layout::Scale(16));
  }

  /* the value with its sign, at the tip of the bar */
  char value[16];
  if (altitude_difference > 0) {
    value[0] = '+';
    FormatUserAltitude(altitude_difference, value + 1, false);
  } else
    FormatUserAltitude(altitude_difference, value, false);

  canvas.Select(*look.font);
  const PixelSize text_size = canvas.CalcTextSize(value);
  const int gap = Layout::Scale(2);
  const int text_y = length >= 0
    ? y0 - length - gap - int(text_size.height)
    : y0 - length + gap;
  const int text_x =
    std::min(rc.right - gap - int(text_size.width),
             cx - int(text_size.width / 2));

  TextInBoxMode style;
  style.shape = LabelShape::OUTLINED;
  TextInBox(canvas, value, {text_x, text_y}, style, rc);
}
