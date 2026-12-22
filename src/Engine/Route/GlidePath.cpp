// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "GlidePath.hpp"
#include "GlideGradient.hpp"
#include "GlideGrid.hpp"
#include "RoutePolars.hpp"
#include "Geo/Flat/FlatProjection.hpp"
#include "Geo/GeoVector.hpp"
#include "Terrain/RasterMap.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

/** Preferred distance between two grid nodes [m]. */
static constexpr double NODE_DISTANCE = 200;

/** This limits memory usage to 0.5 MB, and the CPU time. */
static constexpr unsigned MAX_NODES = 40000;

/**
 * A path of the given length between two points stays inside an
 * ellipse.  Calculate its bounding box.
 */
static GlideGrid::Area
CalcSearchArea(const GeoVector &direct, const double max_length) noexcept
{
  const double major = max_length / 2;
  const double minor =
    std::sqrt(std::max(0., max_length * max_length -
                       direct.distance * direct.distance)) / 2;
  const double s = direct.bearing.sin(), c = direct.bearing.cos();
  const double half_width = std::hypot(major * s, minor * c);
  const double half_height = std::hypot(major * c, minor * s);
  const double center_x = direct.distance * s / 2;
  const double center_y = direct.distance * c / 2;

  return {
    half_width - center_x, half_width + center_x,
    half_height + center_y, half_height - center_y,
  };
}

/**
 * Remove needless points: fly straight as far as possible.
 */
static Route
Straighten(const RasterMap &map, const GlideGradient &gradient,
           const int safety_height, const Route &path) noexcept
{
  /* ignore differences caused by rounding [m] */
  static constexpr double TOLERANCE = 1;

  Route result;
  result.push_back(path.front());

  for (std::size_t i = 0; i + 1 < path.size();) {
    const AGeoPoint from = result.back();

    /* fall back to the next point of the path, which is known to be
       clear */
    std::size_t next = i + 1;
    AGeoPoint to(path[next], from.altitude -
                 (path[i].altitude - path[next].altitude));

    for (std::size_t j = path.size() - 1; j > i + 1; --j) {
      const AGeoPoint shortcut(path[j], from.altitude -
                               gradient.CalcLoss(from, path[j]));
      if (shortcut.altitude + TOLERANCE >= path[j].altitude &&
          IsGlideClear(map, safety_height, from, shortcut)) {
        next = j;
        to = shortcut;
        break;
      }
    }

    result.push_back(to);
    i = next;
  }

  return result;
}

bool
FindGlidePath(const RasterMap &map, const RoutePolars &polars,
              const AGeoPoint &start, const AGeoPoint &goal,
              Route &path) noexcept
{
  if (!map.IsDefined() || !map.IsInside(start) || !map.IsInside(goal))
    return false;

  const GlideGradient gradient{polars, FlatProjection{start}};
  if (!gradient.IsValid())
    return false;

  const GeoVector direct = start.DistanceBearingS(goal);
  const double max_loss = start.altitude - goal.altitude;
  if (max_loss <= 0 || direct.distance * gradient.GetBest() > max_loss)
    return false;

  const int safety_height = polars.GetSafetyHeight();

  const AGeoPoint direct_arrival(goal,
                                 start.altitude - gradient.CalcLoss(direct));
  if (direct_arrival.altitude >= goal.altitude &&
      IsGlideClear(map, safety_height, start, direct_arrival)) {
    path = {start, direct_arrival};
    return true;
  }

  if (!IsGlideClear(map, safety_height, start, start))
    /* already too low */
    return false;

  /* no detours which are out of all proportion */
  const double max_length = std::min(max_loss / gradient.GetBest(),
                                     3 * direct.distance + 10000);

  GlideGrid grid{map, gradient, safety_height, start,
                 CalcSearchArea(direct, max_length),
                 NODE_DISTANCE, MAX_NODES};

  /* A*: the first item is the height lost so far plus the least
     possible loss from there to the goal */
  using Item = std::pair<float, GlideGrid::Node>;
  std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
  std::vector<bool> done(grid.GetNodeCount(), false);

  float best_loss = max_loss;
  GlideGrid::Node last_node = grid.GetStart();

  queue.emplace(0, grid.GetStart());

  while (!queue.empty()) {
    const auto [estimate, node] = queue.top();
    queue.pop();

    if (estimate > best_loss)
      /* no other path can be better */
      break;

    if (done[node])
      continue;

    done[node] = true;

    /* can we go straight to the goal from here? */
    const AGeoPoint from = grid.GetPoint(node);
    const float total_loss = grid.GetLoss(node) +
      gradient.CalcLoss(from, goal);
    if (node != grid.GetStart() && total_loss <= best_loss &&
        IsGlideClear(map, safety_height, from,
                     AGeoPoint(goal, start.altitude - total_loss))) {
      best_loss = total_loss;
      last_node = node;
      continue;
    }

    for (const auto i : grid.Expand(node)) {
      const float new_estimate = grid.GetLoss(i) +
        grid.GetPoint(i).DistanceS(goal) * gradient.GetBest();
      if (new_estimate <= best_loss)
        queue.emplace(new_estimate, i);
    }
  }

  if (last_node == grid.GetStart())
    return false;

  Route result;
  result.emplace_back(goal, start.altitude - best_loss);
  for (auto i = last_node; i != grid.GetStart(); i = grid.GetPrevious(i))
    result.push_back(grid.GetPoint(i));
  result.push_back(start);
  std::reverse(result.begin(), result.end());

  path = Straighten(map, gradient, safety_height, result);
  return true;
}

bool
FindLowestGlidePath(const RasterMap &map, const RoutePolars &polars,
                    const GeoPoint &start, const AGeoPoint &goal,
                    Route &path) noexcept
{
  if (!map.IsDefined() || !map.IsInside(start) || !map.IsInside(goal))
    return false;

  const GlideGradient gradient{polars, FlatProjection{start}};
  if (!gradient.IsValid())
    return false;

  const int safety_height = polars.GetSafetyHeight();
  const GeoVector direct = goal.DistanceBearingS(start);

  /* start with the straight line; a detour must be better */
  static constexpr double INFINITE = std::numeric_limits<double>::infinity();
  double best = CalcGlideStartAltitude(map, safety_height, start, goal,
                                       gradient.CalcLoss(start, goal),
                                       INFINITE);

  /* a larger area would make the grid too coarse for narrow valleys */
  const double max_length = 1.5 * direct.distance + 10000;

  GlideStartGrid grid{map, gradient, safety_height, goal,
                      CalcSearchArea(direct, max_length),
                      NODE_DISTANCE, MAX_NODES};

  /* A* from the goal to the start: the first item is the altitude at
     the node plus the least possible loss on the way there */
  using Item = std::pair<float, GlideGrid::Node>;
  std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
  std::vector<bool> done(grid.GetNodeCount(), false);

  GlideGrid::Node first_node = grid.GetStart();

  queue.emplace(0, grid.GetStart());

  while (!queue.empty()) {
    const auto [estimate, node] = queue.top();
    queue.pop();

    if (estimate >= best)
      /* no other path can be better */
      break;

    if (done[node])
      continue;

    done[node] = true;

    const AGeoPoint to = grid.GetPoint(node);
    const double altitude =
      CalcGlideStartAltitude(map, safety_height, start, to,
                             gradient.CalcLoss(start, to), best);
    if (altitude < best) {
      best = altitude;
      first_node = node;
    }

    for (const auto i : grid.Expand(node, best)) {
      const float new_estimate = grid.GetAltitude(i) +
        grid.GetPoint(i).DistanceS(start) * gradient.GetBest();
      if (new_estimate < best)
        queue.emplace(new_estimate, i);
    }
  }

  if (best == INFINITE)
    return false;

  double shortage = 0;
  Route result;
  result.emplace_back(start, best);
  for (auto i = first_node;; i = grid.GetNext(i)) {
    /* this glide may be above the lowest altitude of that node, because
       the highest terrain is before it */
    const GeoPoint to = grid.GetPoint(i);
    result.emplace_back(to, result.back().altitude -
                        gradient.CalcLoss(result.back(), to));
    shortage = std::max(shortage,
                        grid.GetAltitude(i) - result.back().altitude);
    if (i == grid.GetStart())
      break;
  }

  /* the direction between two nodes is slightly different from that
     assumed by the grid, which matters in strong wind */
  for (auto &i : result)
    i.altitude += shortage;

  path = Straighten(map, gradient, safety_height, result);
  return true;
}
