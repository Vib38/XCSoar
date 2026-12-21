// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "WaypointIconRenderer.hpp"
#include "Look/WaypointLook.hpp"
#include "ui/canvas/Icon.hpp"
#include "ui/canvas/Canvas.hpp"
#include "LiteTileRenderer.hpp"
#include "Screen/Layout.hpp"
#include "WaypointRendererSettings.hpp"
#include "Engine/Waypoint/Waypoint.hpp"
#include "Waypoint/FieldDifficulty.hpp"
#include "util/Macros.hpp"

#include <algorithm>

[[gnu::pure]]
static unsigned
MapIconTargetHeight(const MaskedIcon &icon, unsigned percent) noexcept
{
  const unsigned h = icon.GetSize().height;
  if (h == 0)
    return 0;

  const unsigned scaled = (h * percent + 50U) / 100U;
  return std::max(1U, scaled);
}

[[gnu::pure]]
static const MaskedIcon &
GetWaypointIcon(const WaypointLook &look, const Waypoint &wp,
                bool small_icons, const bool in_task) noexcept
{
  if (small_icons && !in_task)
    return look.small_icon;

  switch (wp.type) {
  case Waypoint::Type::MOUNTAIN_TOP:
    return look.mountain_top_icon;
  case Waypoint::Type::MOUNTAIN_PASS:
    return look.mountain_pass_icon;
  case Waypoint::Type::BRIDGE:
    return look.bridge_icon;
  case Waypoint::Type::TUNNEL:
    return look.tunnel_icon;
  case Waypoint::Type::TOWER:
    return look.tower_icon;
  case Waypoint::Type::OBSTACLE:
    return look.obstacle_icon;
  case Waypoint::Type::POWERPLANT:
    return look.power_plant_icon;
  case Waypoint::Type::THERMAL_HOTSPOT:
    return look.thermal_hotspot_icon;
  case Waypoint::Type::MARKER:
    return look.marker_icon;
  case Waypoint::Type::VOR:
    return look.vor_icon;
  case Waypoint::Type::NDB:
    return look.ndb_icon;
  case Waypoint::Type::DAM:
    return look.dam_icon;
  case Waypoint::Type::CASTLE:
    return look.castle_icon;
  case Waypoint::Type::INTERSECTION:
    return look.intersection_icon;
  case Waypoint::Type::REPORTING_POINT:
    return look.reporting_point_icon;
  case Waypoint::Type::PGTAKEOFF:
    return look.pgtakeoff_icon;
  case Waypoint::Type::PGLANDING:
    return look.pglanding_icon;
  default:
    if (in_task) {
      return look.task_turn_point_icon;
    } else {
      return look.turn_point_icon;
    }
  }
}

static void
DrawLandableBase(Canvas &canvas, const PixelPoint &pt, bool airport,
                 const double radius) noexcept
{
  int iradius = iround(radius);
  if (airport)
    canvas.DrawCircle(pt, iradius);
  else {
    BulkPixelPoint diamond[4];
    diamond[0].x = pt.x + 0;
    diamond[0].y = pt.y - iradius;
    diamond[1].x = pt.x + iradius;
    diamond[1].y = pt.y + 0;
    diamond[2].x = pt.x + 0;
    diamond[2].y = pt.y + iradius;
    diamond[3].x = pt.x - iradius;
    diamond[3].y = pt.y - 0;
    canvas.DrawTriangleFan(diamond, ARRAY_SIZE(diamond));
  }
}

static void
DrawLandableRunway(Canvas &canvas, const PixelPoint &pt,
                   const Angle angle, double radius, double width) noexcept
{
  if (radius <= 0)
    return;

  const auto sc = angle.SinCos();
  const auto x = sc.first, y = sc.second;
  int lx = iround(2 * x * radius) & ~0x1;  // make it a even number
  int ly = iround(2 * y * radius) & ~0x1;
  int wx = iround(-y * width);
  int wy = iround(x * width);

  BulkPixelPoint runway[4];
  runway[0].x = pt.x        - (lx / 2) + (wx / 2);
  runway[0].y = pt.y        + (ly / 2) - (wy / 2);
  runway[1].x = runway[0].x            - wx;
  runway[1].y = runway[0].y            + wy;
  runway[2].x = runway[1].x + lx;
  runway[2].y = runway[1].y - ly;
  runway[3].x = runway[2].x            + wx;
  runway[3].y = runway[2].y            - wy;
  canvas.DrawTriangleFan(runway, ARRAY_SIZE(runway));
}


/**
 * The landable of XCSoar Lite: a disc for an airfield, a rounded
 * square for a field.  Within reach it is filled green; otherwise it is
 * white with a coloured edge, amber when only just out of reach, so the
 * state is told by the filling, too, and not by the colour alone.
 */
static void
DrawLiteLandable(Canvas &canvas, const Waypoint &waypoint, PixelPoint point,
                 WaypointReachability reachable, Angle screen_rotation,
                 double radius) noexcept
{
  Color edge, fill, bar;
  switch (reachable) {
  case WaypointReachability::TERRAIN:
    fill = Color(0x16, 0xa3, 0x4a);
    edge = bar = COLOR_WHITE;
    break;

  case WaypointReachability::STRAIGHT:
  case WaypointReachability::BEST_GLIDE:
    fill = COLOR_WHITE;
    edge = bar = Color(0xb4, 0x53, 0x09);
    break;

  default:
    fill = COLOR_WHITE;
    edge = bar = Color(0x64, 0x74, 0x8b);
    radius *= 0.8;
    break;
  }

  const bool airport = waypoint.IsAirport();
  const auto Shape = [&](double r, Color color) {
    const int i = std::max(iround(r), 1);
    const PixelRect rc{point.x - i, point.y - i, point.x + i, point.y + i};
    FillLiteRoundRect(canvas, rc, unsigned(airport ? i : std::max(i / 3, 1)),
                      color);
  };

  /* a white halo keeps the coloured edge off the relief */
  if (fill == COLOR_WHITE)
    Shape(radius * 1.18, COLOR_WHITE);
  Shape(radius, edge);
  Shape(radius * 0.78, fill);

  if (waypoint.runway.IsDirectionDefined()) {
    canvas.SelectNullPen();
    canvas.Select(Brush(bar));
    DrawLandableRunway(canvas, point,
                       waypoint.runway.GetDirection() - screen_rotation,
                       radius * 0.52, radius * 0.34);
  }

  /* the colour code of the "Guide des aires de sécurité": a red or a
     black mark at the corner */
  const auto difficulty = GetFieldDifficulty(waypoint);
  if (difficulty != FieldDifficulty::NONE) {
    const int offset = iround(radius * 0.85);
    const PixelPoint c{point.x + offset, point.y - offset};
    canvas.SelectNullPen();
    canvas.Select(Brush(COLOR_WHITE));
    canvas.DrawCircle(c, std::max(iround(radius * 0.55), 2));
    canvas.Select(Brush(difficulty == FieldDifficulty::VERY_DIFFICULT
                        ? COLOR_BLACK : Color(0xdc, 0x26, 0x26)));
    canvas.DrawCircle(c, std::max(iround(radius * 0.4), 1));
  }
}

void
WaypointIconRenderer::DrawLandable(const Waypoint &waypoint,
                                   const PixelPoint &point,
                                   WaypointReachability reachable) noexcept
{

  if (!settings.vector_landable_rendering) {
    const MaskedIcon *icon;

    if (reachable == WaypointReachability::TERRAIN)
      icon = waypoint.IsAirport()
        ? &look.airport_reachable_icon
        : &look.field_reachable_icon;
    else if (reachable == WaypointReachability::STRAIGHT ||
             reachable == WaypointReachability::BEST_GLIDE)
      icon = waypoint.IsAirport()
        ? &look.airport_marginal_icon
        : &look.field_marginal_icon;
    else
      icon = waypoint.IsAirport()
        ? &look.airport_unreachable_icon
        : &look.field_unreachable_icon;

    if (icon_size > 0)
      icon->Draw(canvas, point, icon_size);
    else {
      const unsigned th =
        MapIconTargetHeight(*icon, (unsigned)settings.map_waypoint_icon_scale);
      if (th != 0 && th != icon->GetSize().height)
        icon->Draw(canvas, point, th);
      else
        icon->Draw(canvas, point);
    }
    return;
  }

  // SW rendering of landables
  double scale = std::max(Layout::VptScale(settings.landable_rendering_scale),
                          110u) / 177.;

  /* The vector landable is drawn with radius = 10 * scale and the
     reachable ring at 1.5 * radius, giving a total diameter of
     30 * scale.  Derive scale so the full icon fits icon_size. */
  if (icon_size > 0)
    scale = icon_size / 30.;
  else
    scale *= double(settings.map_waypoint_icon_scale) / 100.;

  double radius = 10 * scale;

  if (settings.landable_style ==
      WaypointRendererSettings::LandableStyle::LITE) {
    DrawLiteLandable(canvas, waypoint, point, reachable, screen_rotation,
                     1.15 * radius);
    return;
  }

  canvas.SelectBlackPen();

  const bool is_reachable = reachable != WaypointReachability::INVALID &&
    reachable != WaypointReachability::UNREACHABLE;

  const bool best_glide =
    reachable == WaypointReachability::BEST_GLIDE;

  switch (settings.landable_style) {
  case WaypointRendererSettings::LandableStyle::PURPLE_CIRCLE:
    // Render landable with reachable state
    if (is_reachable) {
      if (best_glide)
        canvas.Select(look.orange_brush);
      else if (reachable == WaypointReachability::TERRAIN)
        canvas.Select(look.reachable_brush);
      else
        canvas.Select(look.terrain_unreachable_brush);
      DrawLandableBase(canvas, point, waypoint.IsAirport(), 1.5 * radius);
    }
    canvas.Select(look.magenta_brush);
    break;

  case WaypointRendererSettings::LandableStyle::LITE:
    /* drawn above */
    break;

  case WaypointRendererSettings::LandableStyle::BW:
    if (best_glide)
      canvas.Select(look.orange_brush);
    else if (is_reachable)
      canvas.Select(reachable == WaypointReachability::TERRAIN
                    ? look.reachable_brush
                    : look.terrain_unreachable_brush);
    else if (waypoint.IsAirport())
      canvas.Select(look.white_brush);
    else
      canvas.Select(look.light_gray_brush);
    break;

  case WaypointRendererSettings::LandableStyle::TRAFFIC_LIGHTS:
    /* Orange is already the straight reach that terrain blocks.
       Best glide is the light red between that and unreachable. */
    if (best_glide)
      canvas.Select(look.terrain_unreachable_brush);
    else if (is_reachable)
      canvas.Select(reachable == WaypointReachability::TERRAIN
                    ? look.reachable_brush
                    : look.orange_brush);
    else
      canvas.Select(look.unreachable_brush);
    break;
  }

  DrawLandableBase(canvas, point, waypoint.IsAirport(), radius);

  // Render runway indication
  const Runway &runway = waypoint.runway;
  if (runway.IsDirectionDefined()) {
    double len;
    if (settings.scale_runway_length && runway.IsLengthDefined())
      len = radius / 2. +
        (((int) runway.GetLength() - 500) / 500) * radius / 4.;
    else
      len = radius;
    len += 2 * scale;
    Angle runwayDrawingAngle = runway.GetDirection() - screen_rotation;
    canvas.Select(look.white_brush);
    DrawLandableRunway(canvas, point, runwayDrawingAngle, len, 5 * scale);
  }
}

void
WaypointIconRenderer::Draw(const Waypoint &waypoint, const PixelPoint &point,
                           WaypointReachability reachable, bool in_task) noexcept
{
  if (waypoint.IsLandable())
    DrawLandable(waypoint, point, reachable);
  else if (icon_size > 0)
    GetWaypointIcon(look, waypoint, small_icons, in_task).Draw(canvas, point,
                                                                icon_size);
  else {
    const auto &icon =
      GetWaypointIcon(look, waypoint, small_icons, in_task);
    const unsigned th =
      MapIconTargetHeight(icon, (unsigned)settings.map_waypoint_icon_scale);
    if (th != 0 && th != icon.GetSize().height)
      icon.Draw(canvas, point, th);
    else
      icon.Draw(canvas, point);
  }
}
