// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Engine/Route/ReachFan.hpp"
#include "Engine/Route/ReachResult.hpp"
#include "Engine/Route/TerrainRoute.hpp"
#include "Geo/GeoPoint.hpp"
#include "Geo/GeoVector.hpp"
#include "Geo/SpeedVector.hpp"
#include "GlideSolvers/GlidePolar.hpp"
#include "GlideSolvers/GlideSettings.hpp"
#include "Terrain/RasterMap.hpp"
#include "TestUtil.hpp"

extern "C" {
#include "jasper/jas_seq.h"
}

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>

static constexpr unsigned N = 64;

static GeoPoint
At(const RasterMap &map, unsigned x, unsigned y) noexcept
{
  return map.GetProjection().UnprojectCoarse(SignedRasterLocation(x, y));
}

static int
HeightAt(const RasterMap &map, unsigned x, unsigned y) noexcept
{
  return map.GetHeight(At(map, x, y)).GetValueOr0();
}

/**
 * One 64x64 tile covering half a degree. The fine tile is loaded, so
 * intersection tests do not fall back to the coarse overview.
 */
static void
LoadTile(RasterMap &map, jas_matrix_t &heights)
{
  auto &cache = map.GetTileCache();
  cache.SetSize({N, N}, {N, N}, {1, 1});
  cache.SetLatLonBounds(-0.25, 0.25, -0.25, 0.25);
  cache.PutOverviewTile(0, {0, 0}, {N, N}, heights);
  cache.PollTiles(SignedRasterLocation(N / 2, N / 2), 1000);
  cache.PutTileData(0, heights);
  map.UpdateProjection();
}

static std::unique_ptr<jas_matrix_t, void (*)(jas_matrix_t *)>
MakeHeights(int fill)
{
  jas_matrix_t *m = jas_matrix_create(N, N);
  for (unsigned y = 0; y < N; ++y)
    for (unsigned x = 0; x < N; ++x)
      jas_matrix_set(m, y, x, fill);
  return {m, jas_matrix_destroy};
}

/** North-south wall with open ground on either side. */
static void
PaintRidge(jas_matrix_t &m, int ridge_height)
{
  for (unsigned y = 20; y <= 44; ++y)
    for (unsigned x = 30; x <= 33; ++x)
      jas_matrix_set(&m, y, x, ridge_height);
}

static RoutePlannerConfig
ReachConfig(RoutePlannerConfig::ReachMode mode) noexcept
{
  RoutePlannerConfig config;
  config.SetDefaults();
  config.mode = RoutePlannerConfig::Mode::TERRAIN;
  config.allow_climb = false;
  config.reach_calc_mode = mode;
  return config;
}

static ReachFan
Solve(TerrainRoute &route, const RoutePlannerConfig &config,
      const AGeoPoint &origin, int height_min_working, bool working)
{
  GlideSettings settings;
  settings.SetDefaults();
  const GlidePolar polar(0);
  route.UpdatePolar(settings, config, polar, polar,
                    SpeedVector(Angle::Zero(), 0), height_min_working);
  return route.SolveReach(origin, config, INT_MAX, true, working);
}

static ReachFan
SolveWind(TerrainRoute &route, const RoutePlannerConfig &config,
          const AGeoPoint &origin, const SpeedVector &wind)
{
  GlideSettings settings;
  settings.SetDefaults();
  const GlidePolar polar(0);
  route.UpdatePolar(settings, config, polar, polar, wind, 0);
  return route.SolveReach(origin, config, INT_MAX, true, false);
}

static std::optional<ReachResult>
Arrival(const TerrainRoute &route, const ReachFan &fan,
        const GeoPoint &dest, int dest_alt)
{
  return fan.FindPositiveArrival(AGeoPoint(dest, dest_alt),
                                 route.GetReachPolar());
}

static void
TestRidgeIntersection(const RasterMap &map)
{
  const GeoPoint origin = At(map, 12, 32);
  const GeoPoint behind = At(map, 50, 32);

  ok1(HeightAt(map, 12, 32) == 0);
  ok1(HeightAt(map, 31, 32) == 2000);

  /* Shallow slope from 800 m meets the 2000 m ridge. */
  const auto hit = map.FirstIntersection(origin, 800, behind, 0,
                                         800, 800, 150, true);
  ok1(static_cast<bool>(hit));

  /* The same line from 4000 m stays above the ridge. */
  const auto clear = map.FirstIntersection(origin, 4000, behind, 0,
                                           4000, 4000, 150, true);
  ok1(!static_cast<bool>(clear));
}

static void
TestFlatReach(const RasterMap &map)
{
  const auto config = ReachConfig(RoutePlannerConfig::ReachMode::STRAIGHT);
  TerrainRoute route;
  route.SetTerrain(&map);

  const AGeoPoint origin(At(map, 16, 32), 350);
  const auto fan = Solve(route, config, origin, 0, false);

  const auto near = Arrival(route, fan, At(map, 22, 32), 0);
  ok1(near && near->IsReachableDirect());
  ok1(near->IsReachableTerrain());
  ok1(std::abs(near->direct - near->terrain) < 50);

  const auto far = Arrival(route, fan, At(map, 63, 32), 0);
  ok1(far && !far->IsReachableDirect());
  ok1(far->terrain_valid == ReachResult::Validity::UNREACHABLE);
}

static void
TestWindReach(const RasterMap &map)
{
  const auto config = ReachConfig(RoutePlannerConfig::ReachMode::STRAIGHT);
  TerrainRoute route;
  route.SetTerrain(&map);

  const AGeoPoint origin(At(map, 32, 32), 800);
  /* Bearing is the direction the wind comes from: from the west. */
  const auto fan = SolveWind(route, config, origin,
                             SpeedVector(Angle::Degrees(270), 8));

  const auto downwind = Arrival(route, fan, At(map, 48, 32), 0);
  const auto upwind = Arrival(route, fan, At(map, 16, 32), 0);
  ok1(downwind && upwind);
  ok1(downwind->direct > upwind->direct);
}

static void
TestWorkingFloor(const RasterMap &map)
{
  const auto config = ReachConfig(RoutePlannerConfig::ReachMode::STRAIGHT);
  TerrainRoute route;
  route.SetTerrain(&map);

  const AGeoPoint origin(At(map, 8, 32), 1200);
  const auto terrain = Solve(route, config, origin, 0, false);
  const auto working = Solve(route, config, origin, 900, true);

  bool separated = false;
  for (unsigned x = 12; x < N - 1; x += 2) {
    const auto dest = At(map, x, 32);
    const auto in_terrain = Arrival(route, terrain, dest, 0);
    const auto in_working = Arrival(route, working, dest, 0);
    if (in_terrain && in_terrain->IsReachableTerrain() &&
        in_working && !in_working->IsReachableTerrain()) {
      separated = true;
      break;
    }
  }
  ok1(separated);
}

static void
TestTooLow(const RasterMap &map)
{
  const auto config = ReachConfig(RoutePlannerConfig::ReachMode::STRAIGHT);
  TerrainRoute route;
  route.SetTerrain(&map);

  GlideSettings settings;
  settings.SetDefaults();
  const GlidePolar polar(0);
  route.UpdatePolar(settings, config, polar, polar,
                    SpeedVector(Angle::Zero(), 0), 0);

  /* At safety height the fan is not scanned. */
  const AGeoPoint origin(At(map, 32, 32),
                         config.safety_height_terrain);
  ReachFan fan;
  ok1(!fan.Solve(origin, route.GetReachPolar(), &map, true));

  const auto arrival = fan.FindPositiveArrival(AGeoPoint(At(map, 40, 32), 0),
                                               route.GetReachPolar());
  ok1(arrival);
  ok1(arrival->terrain_valid == ReachResult::Validity::INVALID);
}

static void
TestRidgeReach(const RasterMap &map)
{
  TerrainRoute route;
  route.SetTerrain(&map);

  const AGeoPoint origin(At(map, 12, 32), 2000);
  const GeoPoint behind = At(map, 50, 32);

  const auto straight_config =
    ReachConfig(RoutePlannerConfig::ReachMode::STRAIGHT);
  const auto straight = Solve(route, straight_config, origin, 0, false);
  const auto straight_arrival = Arrival(route, straight, behind, 0);
  ok1(straight_arrival);
  ok1(!straight_arrival->IsReachableTerrain());

  const auto turning_config =
    ReachConfig(RoutePlannerConfig::ReachMode::TURNING);
  const auto turning = Solve(route, turning_config, origin, 0, false);
  const auto turning_arrival = Arrival(route, turning, behind, 0);
  ok1(turning_arrival);
  ok1(turning_arrival->IsReachableTerrain());
}

/**
 * A map with 512x512 pixels of about 90 m, similar to a real terrain
 * file.  Terrain is 300 m, with north-south walls from the northern
 * edge to #wall_end.
 */
static constexpr unsigned BIG = 512;

struct Wall {
  unsigned x, width;
  int height;
};

static void
LoadBigTile(RasterMap &map, const jas_matrix_t &m)
{
  auto &cache = map.GetTileCache();
  cache.SetSize({BIG, BIG}, {BIG, BIG}, {1, 1});
  cache.SetLatLonBounds(-0.207, 0.207, -0.207, 0.207);
  cache.PutOverviewTile(0, {0, 0}, {BIG, BIG}, m);
  cache.PollTiles(SignedRasterLocation(BIG / 2, BIG / 2), 1000);
  cache.PutTileData(0, m);
  map.UpdateProjection();
}

static void
LoadWalls(RasterMap &map, std::initializer_list<Wall> walls,
          unsigned wall_end = BIG)
{
  jas_matrix_t *m = jas_matrix_create(BIG, BIG);
  for (unsigned y = 0; y < BIG; ++y) {
    for (unsigned x = 0; x < BIG; ++x)
      jas_matrix_set(m, y, x, 300);
    if (y < wall_end)
      for (const auto &w : walls)
        for (unsigned x = w.x; x < w.x + w.width; ++x)
          jas_matrix_set(m, y, x, w.height);
  }

  LoadBigTile(map, *m);
  jas_matrix_destroy(m);
}

/**
 * A wall well above the glide path must block a straight glide,
 * wherever it is and even if it is only one pixel wide.
 */
static void
TestReachNarrowWall(unsigned width)
{
  const auto config = ReachConfig(RoutePlannerConfig::ReachMode::STRAIGHT);
  unsigned missed = 0;
  for (unsigned x = 120; x < 320; x += 5) {
    RasterMap map;
    LoadWalls(map, {{x, width, 3000}});
    TerrainRoute route;
    route.SetTerrain(&map);
    const auto fan = Solve(route, config, AGeoPoint(At(map, 60, 256), 2500),
                           0, false);
    const auto arrival = Arrival(route, fan, At(map, x + 40, 256), 600);
    if (arrival && arrival->IsReachableTerrain())
      ++missed;
  }

  ok1(missed == 0);
}

/** Same argument order as RouteComputer::TerrainWarning(). */
static bool
SolveRoute(TerrainRoute &route, const RasterMap &map,
           const AGeoPoint &aircraft, const AGeoPoint &dest,
           bool allow_climb, double mc)
{
  auto config = ReachConfig(RoutePlannerConfig::ReachMode::STRAIGHT);
  config.allow_climb = allow_climb;
  GlideSettings settings;
  settings.SetDefaults();
  const GlidePolar polar(mc);
  route.UpdatePolar(settings, config, polar, polar,
                    SpeedVector(Angle::Zero(), 0), 0);
  route.SetTerrain(&map);
  return route.Solve(dest, aircraft, config, INT_MAX);
}

/**
 * A 4000 m wall is between an aircraft at 2200 m and its goal.  A low
 * wall near the goal must not make the direct line acceptable, unless
 * the aircraft climbs above the high one first.
 */
static void
TestRouteTwoWalls()
{
  RasterMap map;
  LoadWalls(map, {{200, 40, 4000}, {400, 10, 1200}});

  TerrainRoute route;
  const bool solved = SolveRoute(route, map,
                                 AGeoPoint(At(map, 100, 256), 2200),
                                 AGeoPoint(At(map, 450, 256), 600),
                                 true, 3);
  const auto &path = route.GetSolution();
  ok1(!solved || path.size() > 2 || path.back().altitude >= 4150);
}

/** Without climb, the planner must find a wide gap in a wall. */
static void
TestRouteGapWithoutClimb()
{
  auto m = MakeHeights(300);
  for (unsigned y = 0; y < N; ++y)
    if (y < 20 || y >= 27)
      for (unsigned x = 30; x < 33; ++x)
        jas_matrix_set(m.get(), y, x, 2500);
  RasterMap map;
  LoadTile(map, *m);

  TerrainRoute route;
  const bool solved = SolveRoute(route, map,
                                 AGeoPoint(At(map, 12, 32), 2900),
                                 AGeoPoint(At(map, 50, 32), 600),
                                 false, 0);
  ok1(solved && route.GetSolution().size() > 2);
}

/** The lowest height above terrain on the whole path. */
static double
CalcClearance(const RasterMap &map, const Route &path)
{
  double result = 9999;
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    for (unsigned j = 0; j <= 2000; ++j) {
      const double f = j / 2000.;
      const double altitude = path[i].altitude +
        f * (path[i + 1].altitude - path[i].altitude);
      const GeoPoint p = path[i].Interpolate(path[i + 1], f);
      result = std::min(result,
                        altitude - map.GetHeight(p).GetValueOr0());
    }
  }

  return result;
}

/**
 * A 1500 m wall with a gap in the south.  The best glide path leads
 * through that gap, keeps the safety height and is hardly longer than
 * the two straight lines through the edge of the gap.
 */
static void
TestGlidePath()
{
  static constexpr unsigned WALL_X = 250, WALL_WIDTH = 10, GAP_Y = 330;

  RasterMap map;
  LoadWalls(map, {{WALL_X, WALL_WIDTH, 1500}}, GAP_Y);

  const AGeoPoint start(At(map, 150, 256), 1500);
  const AGeoPoint goal(At(map, 350, 256), 600);

  TerrainRoute route;
  ok1(SolveRoute(route, map, start, goal, false, 0));

  ok1(route.IsGlideSolution());

  const auto &path = route.GetSolution();
  ok1(path.size() > 2);
  ok1(path.back() == start && (const GeoPoint &)path.front() == goal);
  ok1(path.front().altitude >= goal.altitude);

  double length = 0;
  for (std::size_t i = 0; i + 1 < path.size(); ++i)
    length += path[i].DistanceS(path[i + 1]);

  ok1(CalcClearance(map, path) >= 149);

  const double shortest = start.DistanceS(At(map, WALL_X, GAP_Y)) +
    At(map, WALL_X, GAP_Y).DistanceS(At(map, WALL_X + WALL_WIDTH, GAP_Y)) +
    At(map, WALL_X + WALL_WIDTH, GAP_Y).DistanceS(goal);
  ok1(length < shortest * 1.05);

  ok1(route.GetLowestGlide().empty());

  /* too low; the solution shows the way to glide after a climb */
  const AGeoPoint low(start, 1000);
  ok1(!SolveRoute(route, map, low, goal, false, 0));
  ok1(!route.IsGlideSolution());
  const Route lowest = route.GetLowestGlide();
  ok1(lowest.size() > 2 && lowest.back().altitude > low.altitude);
  ok1(route.GetSolution().size() == lowest.size());
  ok1(CalcClearance(map, lowest) >= 149);

  /* the glide is possible from exactly that altitude */
  const auto needed = lowest.back().altitude;
  ok1(SolveRoute(route, map, AGeoPoint(start, needed + 1), goal, false, 0));
  ok1(route.IsGlideSolution());
  ok1(!SolveRoute(route, map, AGeoPoint(start, needed - 10), goal,
                  false, 0));

  /* the glide ratio is that of the selected MacCready setting: this
     one is too fast for the detour */
  ok1(!SolveRoute(route, map, start, goal, false, 5));
  ok1(!route.IsGlideSolution());
  ok1(!route.GetLowestGlide().empty() &&
      route.GetLowestGlide().back().altitude > start.altitude);
}

/**
 * On rough terrain, no path may cut the corner of a pixel which is too
 * high, in any wind.
 */
static void
TestGlidePathClearance()
{
  jas_matrix_t *m = jas_matrix_create(BIG, BIG);
  for (unsigned y = 0; y < BIG; ++y)
    for (unsigned x = 0; x < BIG; ++x)
      /* diagonal ridges and peaks with steep slopes */
      jas_matrix_set(m, y, x, 300 + 12 * ((x + 3 * y) % 60) +
                     15 * ((2 * x + BIG - y) % 45));

  RasterMap map;
  LoadBigTile(map, *m);
  jas_matrix_destroy(m);

  /* this does not allow climbs */
  const auto config = ReachConfig(RoutePlannerConfig::ReachMode::STRAIGHT);

  GlideSettings settings;
  settings.SetDefaults();
  const GlidePolar polar(1);
  const AGeoPoint start(At(map, 256, 256), 1800);

  unsigned n_detours = 0;
  double clearance = 9999;
  for (unsigned i = 0; i < 48; ++i) {
    const SpeedVector wind(Angle::Degrees(i * 50), i % 4 * 5);
    TerrainRoute route;
    route.SetTerrain(&map);
    route.UpdatePolar(settings, config, polar, polar, wind, 0);

    const auto goal = GeoVector(17000, Angle::Degrees(i * 7.5))
      .EndPoint(start);
    if (!route.Solve(AGeoPoint(goal, 1050), start, config, INT_MAX))
      continue;

    const auto &path = route.GetSolution();
    clearance = std::min(clearance, CalcClearance(map, path));
    if (path.size() > 2)
      ++n_detours;
  }

  ok1(n_detours > 5);
  /* one metre for rounding */
  ok1(clearance >= config.safety_height_terrain - 1);
}

/**
 * Turning reach knows the arrival height behind a wall, after a glide
 * through a gap in the south.
 */
static void
TestTurningReachGap()
{
  static constexpr unsigned WALL_X = 250, WALL_WIDTH = 10, GAP_Y = 330;

  RasterMap map;
  LoadWalls(map, {{WALL_X, WALL_WIDTH, 1500}}, GAP_Y);

  const AGeoPoint origin(At(map, 150, 256), 1500);
  const GeoPoint behind = At(map, 350, 256);

  TerrainRoute route;
  route.SetTerrain(&map);
  const auto config = ReachConfig(RoutePlannerConfig::ReachMode::TURNING);
  const auto fan = Solve(route, config, origin, 0, false);

  const auto arrival = Arrival(route, fan, behind, 600);
  ok1(arrival && arrival->IsReachableTerrain());
  ok1(arrival->terrain < arrival->direct);

  /* the route planner uses the same polar here, so it must arrive at
     the same height */
  ok1(SolveRoute(route, map, origin, AGeoPoint(behind, 600), false, 0));
  ok1(std::abs(route.GetSolution().front().altitude -
               arrival->terrain) < 20);

  /* the length of the way is similar, too */
  const auto &path = route.GetSolution();
  double detour = -origin.DistanceS(behind);
  for (std::size_t i = 0; i + 1 < path.size(); ++i)
    detour += path[i].DistanceS(path[i + 1]);
  ok1(arrival->detour > detour - 100);
  ok1(arrival->detour < detour + origin.DistanceS(behind) * 0.04);

  /* too high to arrive after the detour */
  const auto too_high = Arrival(route, fan, behind, arrival->terrain + 1);
  ok1(too_high &&
      too_high->terrain_valid == ReachResult::Validity::UNREACHABLE);
}

int
main()
{
  plan_tests(4 + 5 + 2 + 1 + 3 + 4 + 1 + 2 + 1 + 19 + 2 + 7);

  auto flat = MakeHeights(0);
  RasterMap flat_map;
  LoadTile(flat_map, *flat);
  TestFlatReach(flat_map);
  TestWindReach(flat_map);
  TestWorkingFloor(flat_map);
  TestTooLow(flat_map);

  auto ridge = MakeHeights(0);
  PaintRidge(*ridge, 2000);
  RasterMap ridge_map;
  LoadTile(ridge_map, *ridge);
  TestRidgeIntersection(ridge_map);
  TestRidgeReach(ridge_map);

  TestRouteGapWithoutClimb();
  TestReachNarrowWall(1);
  TestReachNarrowWall(8);
  TestRouteTwoWalls();
  TestGlidePath();
  TestGlidePathClearance();
  TestTurningReachGap();

  return exit_status();
}
