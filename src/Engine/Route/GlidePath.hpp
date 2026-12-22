// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Route.hpp"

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
 * Like FindGlidePath(), but find the path which can be flown from the
 * lowest altitude at the start.
 *
 * The caller must hold a lease on the terrain.
 *
 * @param path filled with the path from start to goal; the altitude
 * of the first point is the lowest one from which this path is clear
 * @return false if not possible at any altitude or if the terrain is
 * not known (@p path is unmodified)
 */
bool
FindLowestGlidePath(const RasterMap &map, const RoutePolars &polars,
                    const GeoPoint &start, const AGeoPoint &goal,
                    Route &path) noexcept;
