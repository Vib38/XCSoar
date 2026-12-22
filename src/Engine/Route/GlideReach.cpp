// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "GlideReach.hpp"
#include "GlideGradient.hpp"
#include "GlideGrid.hpp"
#include "Point.hpp"
#include "RoutePolars.hpp"
#include "Geo/Flat/FlatProjection.hpp"
#include "Terrain/RasterMap.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

/** Preferred distance between two grid nodes [m]. */
static constexpr double NODE_DISTANCE = 200;

/** This limits memory usage and the CPU time. */
static constexpr unsigned MAX_NODES = 50000;

/** Farther fields are left to #FlatTriangleFanTree. */
static constexpr double MAX_RANGE = 40000;

/** The unit of GlideReach::distances [m]. */
static constexpr double DISTANCE_UNIT = 10;

static constexpr int16_t NOT_REACHED = std::numeric_limits<int16_t>::min();

void
GlideReach::Solve(const RasterMap &map, const RoutePolars &polars,
                  const AGeoPoint &origin) noexcept
{
  Clear();

  const GlideGradient gradient{polars, FlatProjection{origin}};
  if (!map.IsDefined() || !map.IsInside(origin) || !gradient.IsValid())
    return;

  const double range = std::min(origin.altitude / gradient.GetBest(),
                                MAX_RANGE);
  if (range <= 0)
    return;

  GlideGrid grid{map, gradient, polars.GetSafetyHeight(), origin,
                 {range, range, range, range}, NODE_DISTANCE, MAX_NODES};

  /* Dijkstra: the first item is the height lost so far */
  using Item = std::pair<float, GlideGrid::Node>;
  std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
  queue.emplace(0, grid.GetStart());

  distances.resize(grid.GetNodeCount());

  while (!queue.empty()) {
    const auto [loss, node] = queue.top();
    queue.pop();

    if (loss > grid.GetLoss(node))
      continue;

    if (node != grid.GetStart()) {
      grid.Straighten(node, gradient);

      /* the previous node is always finished before this one */
      const auto previous = grid.GetPrevious(node);
      const double leg = grid.GetPoint(previous)
        .DistanceS(grid.GetPoint(node));
      distances[node] = std::min(distances[previous] +
                                 std::lround(leg / DISTANCE_UNIT),
                                 long(UINT16_MAX));
    }

    for (const auto i : grid.Expand(node))
      queue.emplace(grid.GetLoss(i), i);
  }

  raster_projection = map.GetProjection();
  first_pixel = grid.GetFirstPixel();
  step = grid.GetStep();
  size = grid.GetSize();

  altitudes.reserve(grid.GetNodeCount());
  for (GlideGrid::Node i = 0; i < grid.GetNodeCount(); ++i)
    altitudes.push_back(grid.GetLoss(i) < GlideGrid::UNREACHED
                        ? int16_t(origin.altitude - grid.GetLoss(i))
                        : NOT_REACHED);
}

inline IntPoint2D
GlideReach::FindNode(const GeoPoint &location) const noexcept
{
  const auto pixel = raster_projection.ProjectCoarse(location);
  return {
    int(std::lround(double(pixel.x - first_pixel.x) / step.x)),
    int(std::lround(double(pixel.y - first_pixel.y) / step.y)),
  };
}

bool
GlideReach::IsCovered(const GeoPoint &location) const noexcept
{
  if (altitudes.empty())
    return false;

  const auto node = FindNode(location);
  return node.x > 0 && node.y > 0 &&
    node.x < size.x - 1 && node.y < size.y - 1;
}

std::optional<GlideReach::Arrival>
GlideReach::GetArrival(const GeoPoint &location, const RoutePolars &polars,
                       const FlatProjection &projection) const noexcept
{
  /* the short way from the closest nodes is not checked for terrain,
     because this object may outlive it */
  const auto flat_location = projection.ProjectInteger(location);
  const auto center = FindNode(location);
  std::optional<Arrival> result;

  for (int y = center.y - 1; y <= center.y + 1; ++y) {
    for (int x = center.x - 1; x <= center.x + 1; ++x) {
      const std::size_t node = y * size.x + x;
      const int altitude = altitudes[node];
      if (altitude == NOT_REACHED)
        continue;

      const GeoPoint from = raster_projection.UnprojectCenter({
          first_pixel.x + x * step.x, first_pixel.y + y * step.y});
      const AFlatGeoPoint flat_from(projection.ProjectInteger(from),
                                    altitude);
      const int arrival = polars.CalcGlideArrival(flat_from, flat_location,
                                                  projection);
      if (!result || arrival > result->altitude)
        result = Arrival{
          arrival,
          distances[node] * DISTANCE_UNIT + from.DistanceS(location),
        };
    }
  }

  return result;
}
