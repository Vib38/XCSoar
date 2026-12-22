// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "GlideGrid.hpp"
#include "GlideGradient.hpp"
#include "Geo/GeoVector.hpp"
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

bool
IsGlideClear(const RasterMap &map, const int safety_height,
             const AGeoPoint &start, const AGeoPoint &end) noexcept
{
  const auto &projection = map.GetProjection();
  const auto get_pixel = [&](double f) noexcept {
    return projection.ProjectCoarse(start.Interpolate(end, f));
  };

  /* with that many steps, each one gets at most to the next column
     and to the next row */
  const unsigned n = 1 + ManhattanDistance(get_pixel(0), get_pixel(1));

  const auto is_clear = [&](SignedRasterLocation pixel,
                            unsigned i) noexcept {
    const int terrain = GetTerrainHeight(map, pixel);
    return terrain != UNKNOWN_TERRAIN &&
      start.altitude + (end.altitude - start.altitude) * i / n >=
      terrain + safety_height;
  };

  /* most long lines hit a mountain; find that quickly */
  for (unsigned i = 0; i < n; i += 16)
    if (!is_clear(get_pixel(double(i) / n), i))
      return false;

  auto previous = get_pixel(0);
  for (unsigned i = 1; i <= n; ++i) {
    const auto pixel = get_pixel(double(i) / n);
    if (!is_clear(pixel, i))
      return false;

    if (pixel.x != previous.x && pixel.y != previous.y &&
        /* this step goes through one of these two, too */
        (!is_clear({pixel.x, previous.y}, i) ||
         !is_clear({previous.x, pixel.y}, i)))
      return false;

    previous = pixel;
  }

  return true;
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

GlideGrid::GlideGrid(const RasterMap &_map, const GlideGradient &gradient,
                     const int _safety_height, const AGeoPoint &_start,
                     const Area &area, const double node_distance,
                     const unsigned max_nodes) noexcept
  :map(_map), safety_height(_safety_height), start(_start),
   start_pixel(map.GetProjection().ProjectCoarse(_start))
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

  const double node_width = step.x * pixel_width;
  const double node_height = step.y * pixel_height;

  start_node.x = 1 + int(area.west / node_width);
  start_node.y = 1 + int(area.north / node_height);
  size.x = start_node.x + 2 + int(area.east / node_width);
  size.y = start_node.y + 2 + int(area.south / node_height);

  for (std::size_t i = 0; i < NEIGHBOURS.size(); ++i) {
    const double x = NEIGHBOURS[i].x * node_width;
    const double y = NEIGHBOURS[i].y * node_height;
    neighbour_loss[i] = gradient.CalcLoss(GeoVector(std::hypot(x, y),
                                                    Angle::FromXY(-y, x)));
  }

  const std::size_t n = std::size_t(size.x) * size.y;
  terrain.resize(n, -1);
  loss.resize(n, UNREACHED);
  previous.resize(n);

  loss[GetStart()] = 0;
}

SignedRasterLocation
GlideGrid::GetPixel(const Node node) const noexcept
{
  return {
    start_pixel.x + (int(node % size.x) - start_node.x) * step.x,
    start_pixel.y + (int(node / size.x) - start_node.y) * step.y,
  };
}

AGeoPoint
GlideGrid::GetPoint(const Node node) const noexcept
{
  if (node == GetStart())
    /* the exact location, not that of the pixel */
    return start;

  return AGeoPoint(map.GetProjection().UnprojectCenter(GetPixel(node)),
                   start.altitude - loss[node]);
}

bool
GlideGrid::FindNode(const GeoPoint &location, Node &node) const noexcept
{
  const auto delta =
    map.GetProjection().ProjectCoarse(location) - start_pixel;
  const Offset offset{int(std::lround(double(delta.x) / step.x)),
                      int(std::lround(double(delta.y) / step.y))};
  return GetNeighbour(GetStart(), offset, node);
}

inline bool
GlideGrid::GetNeighbour(const Node node, const Offset offset,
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
GlideGrid::GetTerrain(const Node node) noexcept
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
GlideGrid::IsLegClear(const Node node, const Offset offset,
                      const Node neighbour, const float new_loss) noexcept
{
  /* quick check: is the terrain low enough in the whole area around
     the leg? */
  const double floor = start.altitude - new_loss - safety_height;
  bool clear = true;
  for (int y = 0; clear && y <= std::abs(offset.y); ++y) {
    for (int x = 0; clear && x <= std::abs(offset.x); ++x) {
      Node i;
      clear = GetNeighbour(node, {offset.x < 0 ? -x : x,
                                  offset.y < 0 ? -y : y}, i) &&
        GetTerrain(i) <= floor;
    }
  }

  if (clear)
    return true;

  const AGeoPoint to(map.GetProjection().UnprojectCenter(GetPixel(neighbour)),
                     start.altitude - new_loss);
  return IsGlideClear(map, safety_height, GetPoint(node), to);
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
