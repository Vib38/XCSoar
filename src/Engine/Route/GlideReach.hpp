// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Terrain/RasterLocation.hpp"
#include "Terrain/RasterProjection.hpp"

#include <cstdint>
#include <optional>
#include <vector>

class FlatProjection;
class RasterMap;
class RoutePolars;
struct AGeoPoint;
struct GeoPoint;

/**
 * The altitudes of arrival all around the aircraft, after a glide
 * around terrain.
 */
class GlideReach {
  /** copied, because this object may outlive the terrain */
  RasterProjection raster_projection;

  SignedRasterLocation first_pixel;

  /** Terrain pixels between two nodes. */
  IntPoint2D step;

  IntPoint2D size{0, 0};

  /** This memory is limited to 0.1 MB. */
  std::vector<int16_t> altitudes;

  /**
   * The length of the way to each node [10 m]; undefined if it is not
   * reached.  This memory is limited to 0.1 MB, too.
   */
  std::vector<uint16_t> distances;

public:
  struct Arrival {
    /** the altitude of arrival */
    int altitude;

    /** the length of the way [m] */
    double distance;
  };

  /** Mark this object as "not solved". */
  void Clear() noexcept {
    altitudes.clear();
    distances.clear();
  }

  /** The caller must hold a lease on the terrain. */
  void Solve(const RasterMap &map, const RoutePolars &polars,
             const AGeoPoint &origin) noexcept;

  /** Is this location in the area which has been searched? */
  [[gnu::pure]]
  bool IsCovered(const GeoPoint &location) const noexcept;

  /**
   * @param location a covered location
   * @return std::nullopt if it is not reachable
   */
  [[gnu::pure]]
  std::optional<Arrival>
  GetArrival(const GeoPoint &location, const RoutePolars &polars,
             const FlatProjection &projection) const noexcept;

private:
  /** @return the node closest to the location */
  [[gnu::pure]]
  IntPoint2D FindNode(const GeoPoint &location) const noexcept;
};
