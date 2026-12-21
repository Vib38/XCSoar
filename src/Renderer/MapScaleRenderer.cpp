// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "MapScaleRenderer.hpp"
#include "LiteTileRenderer.hpp"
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
  return font.GetHeight() + Layout::Scale(9);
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
  const double length = RoundLength(Layout::Scale(56) / pixels_per_meter);
  if (!std::isfinite(length) || length <= 0)
    return rc.left;

  const int bar = iround(length * pixels_per_meter);

  const Font &font = *look.overlay_font;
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

  const int padding = Layout::Scale(6);
  const int tick = Layout::Scale(4);
  const int height = int(GetMapScaleBandHeight(font));
  const int width = std::max(bar, text_width) + 2 * padding;

  // check if window too small to bother drawing
  if (width * 2 > int(rc.GetWidth()))
    return rc.left;

  const PixelRect tag{rc.left, rc.bottom - height, rc.left + width,
                      rc.bottom};
  DrawLiteTag(canvas, tag);

  const int text_y = tag.top + Layout::Scale(1);
  canvas.SetBackgroundTransparent();
  canvas.SetTextColor(HasColors() ? COLOR_TEXT : COLOR_BLACK);
  canvas.DrawText({tag.left + padding, text_y}, buffer);

  const int y = tag.bottom - Layout::Scale(5);
  const int left = tag.left + padding;
  canvas.Select(Pen(std::max(Layout::ScalePenWidth(1), 2u),
                    HasColors() ? COLOR_TEXT : COLOR_BLACK));
  const BulkPixelPoint line[] = {
    {left, y - tick}, {left, y}, {left + bar, y}, {left + bar, y - tick},
  };
  canvas.DrawPolyline(line, 4);

  return tag.right;
}
