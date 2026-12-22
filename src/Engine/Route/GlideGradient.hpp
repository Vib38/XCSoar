// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "RoutePolar.hpp"

#include <array>
#include <limits>

class FlatProjection;
class RoutePolars;
struct GeoPoint;
struct GeoVector;

/**
 * The height lost per metre over ground, by direction.
 */
class GlideGradient {
  /** zero if gliding in this direction is not possible */
  std::array<double, ROUTEPOLAR_POINTS> gradients;

  double best = std::numeric_limits<double>::infinity();

public:
  GlideGradient(const RoutePolars &polars,
                const FlatProjection &projection) noexcept;

  /** Is it possible to glide at all? */
  bool IsValid() const noexcept {
    return best < std::numeric_limits<double>::infinity();
  }

  /** The least height loss per metre of all directions. */
  double GetBest() const noexcept {
    return best;
  }

  /** @return the height loss [m], infinite if not possible */
  [[gnu::pure]]
  double CalcLoss(const GeoVector &vector) const noexcept;

  [[gnu::pure]]
  double CalcLoss(const GeoPoint &from, const GeoPoint &to) const noexcept;
};
