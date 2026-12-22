// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "MapScaleRenderer.hpp"
#include "TextInBox.hpp"
#include "Asset.hpp"
#include "Look/Colors.hpp"
#include "Math/Util.hpp"
#include "Units/Units.hpp"
#include "ui/canvas/Pen.hpp"
#include "util/StaticString.hxx"

#include <algorithm>
#include <cmath>
#include "ui/canvas/Canvas.hpp"
#include "ui/canvas/Font.hpp"
#include "Screen/Layout.hpp"
#include "Projection/WindowProjection.hpp"
#include "Look/OverlayLook.hpp"
#include "util/StaticString.hxx"
#include "Formatter/UserUnits.hpp"

unsigned
GetMapScaleBandHeight(const Font &font) noexcept
{
  return font.GetHeight() + Layout::Scale(5);
}

unsigned
GetMapScaleAndTitleClearance(const Font &font) noexcept
{
  return GetMapScaleBandHeight(font)
    + font.GetHeight() + Layout::GetTextPadding();
}

/**
 * The longest round length (1, 2 or 5 times a power of ten in the
 * user's unit) not above @p max, in metres.
 */
[[gnu::pure]]
static double
RoundLength(double max) noexcept
{
  const double user = Units::ToUserDistance(max);
  const double unit = max / user;
  const double power = std::pow(10, std::floor(std::log10(user)));
  const double factor = user / power;
  return unit * power * (factor >= 5 ? 5 : (factor >= 2 ? 2 : 1));
}

int
RenderMapScale(Canvas &canvas,
               const WindowProjection& projection,
               const PixelRect &rc,
               const OverlayLook &look,
               unsigned contour_spacing_m)
{
  if (!projection.IsValid())
    return rc.left;

  const double map_width = projection.GetScreenWidthMeters();
  const double pixels_per_meter =
    projection.GetScreenSize().width / map_width;
  const double length = RoundLength(Layout::Scale(44) / pixels_per_meter);
  if (!std::isfinite(length) || length <= 0)
    return rc.left;

  const int bar = iround(length * pixels_per_meter);

  const Font &font = look.small_font;
  canvas.Select(font);
  StaticString<80> buffer;
  /* the length is round: "5 km", not "5.0 km" */
  if (const double user = Units::ToUserDistance(length); user >= 1)
    buffer.Format("%.0f %s", user, Units::GetDistanceName());
  else
    FormatUserMapScale(length, buffer.buffer(), true);
  if (contour_spacing_m > 0)
    buffer.AppendFormat("  / %s",
                        FormatUserAltitude(contour_spacing_m).c_str());
  const int text_width = canvas.CalcTextWidth(buffer);

  const int padding = Layout::Scale(4);
  const int tick = Layout::Scale(3);
  const int width = std::max(bar, text_width) + 2 * padding;

  // check if window too small to bother drawing
  if (width * 2 > int(rc.GetWidth()))
    return rc.left;

  /* no box: a thin bar and small text with a halo hide less of the
     map */
  const int left = rc.left + padding;
  const int y = rc.bottom - Layout::Scale(3);
  const Color color = HasColors() ? COLOR_TEXT : COLOR_BLACK;
  const BulkPixelPoint line[] = {
    {left, y - tick}, {left, y}, {left + bar, y}, {left + bar, y - tick},
  };
  const unsigned pen_width = std::max(Layout::ScalePenWidth(1), 2u);
  canvas.Select(Pen(3 * pen_width, COLOR_WHITE));
  canvas.DrawPolyline(line, 4);
  canvas.Select(Pen(pen_width, color));
  canvas.DrawPolyline(line, 4);

  canvas.SetBackgroundTransparent();
  RenderShadowedText(canvas, buffer,
                     {left, rc.bottom - int(GetMapScaleBandHeight(font))},
                     false, color);

  return left + std::max(bar, text_width);
}
