// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Engine/Route/ReachFan.hpp"
#include "Engine/Route/ReachResult.hpp"
#include "Engine/Route/TerrainRoute.hpp"
#include "Geo/GeoPoint.hpp"
#include "Geo/SpeedVector.hpp"
#include "GlideSolvers/GlidePolar.hpp"
#include "GlideSolvers/GlideSettings.hpp"
#include "Terrain/RasterMap.hpp"
#include "TestUtil.hpp"

extern "C" {
#include "jasper/jas_seq.h"
}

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

  auto &cache = map.GetTileCache();
  cache.SetSize({BIG, BIG}, {BIG, BIG}, {1, 1});
  cache.SetLatLonBounds(-0.207, 0.207, -0.207, 0.207);
  cache.PutOverviewTile(0, {0, 0}, {BIG, BIG}, *m);
  cache.PollTiles(SignedRasterLocation(BIG / 2, BIG / 2), 1000);
  cache.PutTileData(0, *m);
  map.UpdateProjection();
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
 * wall near the goal must not make the direct line acceptable.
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
  ok1(!(solved && route.GetSolution().size() == 2));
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

int
main()
{
  plan_tests(4 + 5 + 2 + 1 + 3 + 4 + 1 + 2 + 1);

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

  return exit_status();
}
