// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Route.hpp"

#include <optional>

class RasterMap;
class RoutePolars;

/**
 * Find the pure glide path which loses the least height between two
 * points, i.e. the shortest one if there is no wind.  All along the
 * path, the aircraft stays above terrain by the configured safety
 * height.
 *
 * Unlike #RoutePlanner, this never assumes a climb.  The glide
 * performance is that of the given #RoutePolars.
 *
 * The caller must hold a lease on the terrain.
 *
 * @param start the aircraft
 * @param goal the destination with its minimum arrival altitude
 * @param path filled with the path from start to goal; the altitude
 * of each point is that of the aircraft, and the last one is the
 * arrival altitude
 * @return false if there is no such path or if the terrain is not
 * known (@p path is unmodified)
 */
bool
FindGlidePath(const RasterMap &map, const RoutePolars &polars,
              const AGeoPoint &start, const AGeoPoint &goal,
              Route &path) noexcept;

/**
 * Calculate the lowest altitude above the start from which
 * FindGlidePath() has a chance.  It is slightly too high if the path
 * has many bends.
 *
 * The caller must hold a lease on the terrain.
 *
 * @return std::nullopt if not possible at any altitude or if the
 * terrain is not known
 */
[[gnu::pure]]
std::optional<double>
CalcGlidePathStartAltitude(const RasterMap &map, const RoutePolars &polars,
                           const GeoPoint &start,
                           const AGeoPoint &goal) noexcept;
