// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "GlideGrid.hpp"
#include "GlideGradient.hpp"
#include "Terrain/RasterMap.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

/** The terrain is not known here; never fly there. */
static constexpr int UNKNOWN_TERRAIN = std::numeric_limits<int>::max();

[[gnu::pure]]
static int
GetTerrainHeight(const RasterMap &map, SignedRasterLocation pixel) noexcept
{
  const GeoPoint location = map.GetProjection().UnprojectCenter(pixel);
  if (!map.IsInside(location))
    return UNKNOWN_TERRAIN;

  const auto height = map.GetHeight(location);
  return height.IsInvalid() ? UNKNOWN_TERRAIN : height.GetValueOr0();
}

/**
 * Call a function for each terrain pixel which is touched by a straight
 * line, until it returns false.
 *
 * @param f gets the pixel and its position on the line (0 to 1)
 * @return false if one of the calls has returned false
 */
template<typename F>
static bool
CheckPixels(const RasterMap &map, const GeoPoint &start, const GeoPoint &end,
            F &&f) noexcept
{
  const auto &projection = map.GetProjection();
  const auto get_pixel = [&](double position) noexcept {
    return projection.ProjectCoarse(start.Interpolate(end, position));
  };

  /* with that many steps, each one gets at most to the next column
     and to the next row */
  const unsigned n = 1 + ManhattanDistance(get_pixel(0), get_pixel(1));

  /* most long lines hit a mountain; find that quickly */
  for (unsigned i = 0; i < n; i += 16)
    if (!f(get_pixel(double(i) / n), double(i) / n))
      return false;

  auto previous = get_pixel(0);
  for (unsigned i = 1; i <= n; ++i) {
    const double position = double(i) / n;
    const auto pixel = get_pixel(position);
    if (!f(pixel, position))
      return false;

    if (pixel.x != previous.x && pixel.y != previous.y &&
        /* this step goes through one of these two, too */
        (!f(SignedRasterLocation{pixel.x, previous.y}, position) ||
         !f(SignedRasterLocation{previous.x, pixel.y}, position)))
      return false;

    previous = pixel;
  }

  return true;
}

bool
IsGlideClear(const RasterMap &map, const int safety_height,
             const AGeoPoint &start, const AGeoPoint &end) noexcept
{
  return CheckPixels(map, start, end, [&](SignedRasterLocation pixel,
                                          double position) noexcept {
    const int terrain = GetTerrainHeight(map, pixel);
    return terrain != UNKNOWN_TERRAIN &&
      start.altitude + (end.altitude - start.altitude) * position >=
      terrain + safety_height;
  });
}

double
CalcGlideStartAltitude(const RasterMap &map, const int safety_height,
                       const GeoPoint &start, const AGeoPoint &end,
                       const double loss, const double limit) noexcept
{
  double result = end.altitude + loss;
  if (result < limit &&
      CheckPixels(map, start, end, [&](SignedRasterLocation pixel,
                                       double position) noexcept {
        const int terrain = GetTerrainHeight(map, pixel);
        if (terrain == UNKNOWN_TERRAIN)
          return false;

        result = std::max(result, terrain + safety_height + loss * position);
        return result < limit;
      }))
    return result;

  return std::numeric_limits<double>::infinity();
}

/** Measure many pixels to avoid rounding errors. */
static constexpr unsigned N_PIXELS = 100;

/**
 * @param north the distance from the location to the north [m]
 */
[[gnu::pure]]
static double
GetPixelWidth(const RasterProjection &projection, const GeoPoint &location,
              const double north) noexcept
{
  const GeoPoint a = GeoVector(std::abs(north), north > 0
                               ? Angle::Zero()
                               : Angle::HalfCircle()).EndPoint(location);
  const Angle width =
    projection.WidthToAngle(N_PIXELS << RasterTraits::SUBPIXEL_BITS);
  return a.DistanceS(GeoPoint(a.longitude + width, a.latitude)) / N_PIXELS;
}

[[gnu::pure]]
static double
GetPixelHeight(const RasterProjection &projection,
               const GeoPoint &location) noexcept
{
  const Angle height =
    projection.HeightToAngle(N_PIXELS << RasterTraits::SUBPIXEL_BITS);
  return location.DistanceS(GeoPoint(location.longitude,
                                     location.latitude - height)) / N_PIXELS;
}

TerrainGrid::TerrainGrid(const RasterMap &_map, const int _safety_height,
                         const GeoPoint &start, const Area &area,
                         const double node_distance,
                         const unsigned max_nodes) noexcept
  :map(_map), safety_height(_safety_height),
   start_pixel(map.GetProjection().ProjectCoarse(start))
{
  const auto &projection = map.GetProjection();
  const double width = area.west + area.east;
  const double height = area.north + area.south;
  const double distance = std::max(node_distance,
                                   std::sqrt(width * height / max_nodes));

  /* pixels get wider towards the equator; the largest ones in this
     area make sure that the height loss is not underestimated */
  const double pixel_width =
    std::max(GetPixelWidth(projection, start, area.north),
             GetPixelWidth(projection, start, -area.south));
  const double pixel_height = GetPixelHeight(projection, start);

  step.x = std::max(1, int(std::ceil(distance / pixel_width)));
  step.y = std::max(1, int(std::ceil(distance / pixel_height)));

  node_width = step.x * pixel_width;
  node_height = step.y * pixel_height;

  start_node.x = 1 + int(area.west / node_width);
  start_node.y = 1 + int(area.north / node_height);
  size.x = start_node.x + 2 + int(area.east / node_width);
  size.y = start_node.y + 2 + int(area.south / node_height);

  terrain.resize(std::size_t(size.x) * size.y, -1);
}

SignedRasterLocation
TerrainGrid::GetPixel(const Node node) const noexcept
{
  return {
    start_pixel.x + (int(node % size.x) - start_node.x) * step.x,
    start_pixel.y + (int(node / size.x) - start_node.y) * step.y,
  };
}

GeoPoint
TerrainGrid::GetCenter(const Node node) const noexcept
{
  return map.GetProjection().UnprojectCenter(GetPixel(node));
}

GeoVector
TerrainGrid::GetNeighbourVector(const std::size_t i) const noexcept
{
  const double x = NEIGHBOURS[i].x * node_width;
  const double y = NEIGHBOURS[i].y * node_height;
  return {std::hypot(x, y), Angle::FromXY(-y, x)};
}

bool
TerrainGrid::GetNeighbour(const Node node, const Offset offset,
                          Node &neighbour) const noexcept
{
  const int x = int(node % size.x) + offset.x;
  const int y = int(node / size.x) + offset.y;
  if (x < 0 || y < 0 || x >= size.x || y >= size.y)
    return false;

  neighbour = y * size.x + x;
  return true;
}

inline int
TerrainGrid::GetTerrain(const Node node) noexcept
{
  int &result = terrain[node];
  if (result < 0) {
    const auto center = GetPixel(node);
    const int rx = (step.x + 1) / 2, ry = (step.y + 1) / 2;
    result = 0;
    for (int y = -ry; y <= ry; ++y)
      for (int x = -rx; x <= rx; ++x)
        result = std::max(result,
                          GetTerrainHeight(map, {center.x + x, center.y + y}));
  }

  return result;
}

bool
TerrainGrid::IsAreaBelow(const Node node, const Offset offset,
                         const double altitude) noexcept
{
  for (int y = 0; y <= std::abs(offset.y); ++y) {
    for (int x = 0; x <= std::abs(offset.x); ++x) {
      Node i;
      if (!GetNeighbour(node, {offset.x < 0 ? -x : x,
                               offset.y < 0 ? -y : y}, i) ||
          GetTerrain(i) > altitude)
        return false;
    }
  }

  return true;
}

bool
TerrainGrid::IsLineClear(const Node from, const double from_altitude,
                         const Node to, const double to_altitude) noexcept
{
  const Offset a(from % size.x, from / size.x);
  const Offset d(int(to % size.x) - a.x, int(to / size.x) - a.y);

  /* with that many steps, each one gets at most to the next column
     and to the next row */
  const int n = 1 + std::abs(d.x) + std::abs(d.y);

  const auto round_div = [](int value, int divisor) noexcept {
    return (2 * std::abs(value) + divisor) / (2 * divisor) *
      (value < 0 ? -1 : 1);
  };

  Offset previous = a;
  for (int i = 0; i <= n; ++i) {
    const Offset p(a.x + round_div(d.x * i, n), a.y + round_div(d.y * i, n));

    /* the altitude after the next step, because this node has not been
       left yet */
    const double floor = from_altitude + (to_altitude - from_altitude) *
      std::min(i + 1, n) / n - safety_height;

    if (GetTerrain(p.y * size.x + p.x) > floor ||
        (p.x != previous.x && p.y != previous.y &&
         /* this step goes through one of these two, too */
         (GetTerrain(previous.y * size.x + p.x) > floor ||
          GetTerrain(p.y * size.x + previous.x) > floor)))
      return false;

    previous = p;
  }

  return true;
}

GlideGrid::GlideGrid(const RasterMap &_map, const GlideGradient &gradient,
                     const int _safety_height, const AGeoPoint &_start,
                     const Area &area, const double node_distance,
                     const unsigned max_nodes) noexcept
  :TerrainGrid(_map, _safety_height, _start, area, node_distance, max_nodes),
   start(_start)
{
  for (std::size_t i = 0; i < NEIGHBOURS.size(); ++i)
    neighbour_loss[i] = gradient.CalcLoss(GetNeighbourVector(i));

  loss.resize(GetNodeCount(), UNREACHED);
  previous.resize(GetNodeCount());

  loss[GetStart()] = 0;
}

AGeoPoint
GlideGrid::GetPoint(const Node node) const noexcept
{
  if (node == GetStart())
    /* the exact location, not that of the pixel */
    return start;

  return AGeoPoint(GetCenter(node), start.altitude - loss[node]);
}

inline bool
GlideGrid::IsLegClear(const Node node, const Offset offset,
                      const Node neighbour, const float new_loss) noexcept
{
  const double altitude = start.altitude - new_loss;

  /* quick check: is the terrain low enough in the whole area around
     the leg? */
  return IsAreaBelow(node, offset, altitude - safety_height) ||
    IsGlideClear(map, safety_height, GetPoint(node),
                 AGeoPoint(GetCenter(neighbour), altitude));
}

void
GlideGrid::Straighten(const Node node, const GlideGradient &gradient) noexcept
{
  /* ignore differences caused by rounding [m] */
  static constexpr float TOLERANCE = 1;

  if (node == GetStart() || previous[node] == GetStart())
    return;

  const Node from = previous[previous[node]];
  const AGeoPoint from_point = GetPoint(from);
  const GeoPoint to = GetCenter(node);
  const float new_loss = loss[from] + gradient.CalcLoss(from_point, to);
  if (new_loss <= loss[node] + TOLERANCE &&
      IsLineClear(from, from_point.altitude,
                  node, start.altitude - new_loss)) {
    loss[node] = new_loss;
    previous[node] = from;
  }
}

GlideGrid::NodeList
GlideGrid::Expand(const Node node) noexcept
{
  NodeList improved;
  improved.clear();

  for (std::size_t i = 0; i < NEIGHBOURS.size(); ++i) {
    Node neighbour;
    if (!GetNeighbour(node, NEIGHBOURS[i], neighbour))
      continue;

    const float new_loss = loss[node] + neighbour_loss[i];
    if (new_loss >= loss[neighbour] ||
        !IsLegClear(node, NEIGHBOURS[i], neighbour, new_loss))
      continue;

    loss[neighbour] = new_loss;
    previous[neighbour] = node;
    improved.push_back(neighbour);
  }

  return improved;
}

GlideStartGrid::GlideStartGrid(const RasterMap &_map,
                               const GlideGradient &gradient,
                               const int _safety_height,
                               const AGeoPoint &_goal, const Area &area,
                               const double node_distance,
                               const unsigned max_nodes) noexcept
  :TerrainGrid(_map, _safety_height, _goal, area, node_distance, max_nodes),
   goal(_goal)
{
  for (std::size_t i = 0; i < NEIGHBOURS.size(); ++i) {
    const auto vector = GetNeighbourVector(i);
    neighbour_loss[i] = gradient.CalcLoss({vector.distance,
                                           vector.bearing.Reciprocal()});
  }

  altitudes.resize(GetNodeCount(), UNREACHED);
  next.resize(GetNodeCount());
  altitudes[GetStart()] = goal.altitude;
}

AGeoPoint
GlideStartGrid::GetPoint(const Node node) const noexcept
{
  if (node == GetStart())
    /* the exact location, not that of the pixel */
    return goal;

  return AGeoPoint(GetCenter(node), altitudes[node]);
}

GlideStartGrid::NodeList
GlideStartGrid::Expand(const Node node, const double limit) noexcept
{
  NodeList improved;
  improved.clear();

  const AGeoPoint to = GetPoint(node);

  for (std::size_t i = 0; i < NEIGHBOURS.size(); ++i) {
    Node neighbour;
    if (!GetNeighbour(node, NEIGHBOURS[i], neighbour))
      continue;

    const double max_altitude = std::min<double>(limit, altitudes[neighbour]);
    double altitude = to.altitude + neighbour_loss[i];
    if (altitude >= max_altitude)
      continue;

    if (!IsAreaBelow(node, NEIGHBOURS[i], to.altitude - safety_height))
      altitude = CalcGlideStartAltitude(map, safety_height,
                                        GetCenter(neighbour), to,
                                        neighbour_loss[i], max_altitude);

    if (float(altitude) < altitudes[neighbour]) {
      altitudes[neighbour] = altitude;
      next[neighbour] = node;
      improved.push_back(neighbour);
    }
  }

  return improved;
}
