// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "GlideGradient.hpp"
#include "RouteLink.hpp"
#include "RoutePolars.hpp"
#include "Geo/Flat/FlatProjection.hpp"
#include "Geo/GeoVector.hpp"

#include <algorithm>
#include <cmath>

/**
 * #RoutePolar starts in the east and goes counterclockwise.  Because
 * the number of its points is not a multiple of four, none of them is
 * in the north; this is the offset of the first one after that.
 */
static constexpr double FIRST_DIRECTION = (ROUTEPOLAR_POINTS % 4) / 4.;

GlideGradient::GlideGradient(const RoutePolars &polars,
                             const FlatProjection &projection) noexcept
{
  /* long enough to make rounding to integers irrelevant */
  static constexpr double RADIUS = 10000;

  const RoutePoint origin{FlatGeoPoint{0, 0}, 0};

  for (unsigned i = 0; i < ROUTEPOLAR_POINTS; ++i) {
    const Angle angle = Angle::FullCircle() *
      ((i + FIRST_DIRECTION) / ROUTEPOLAR_POINTS);
    const RoutePoint end{FlatGeoPoint{int(RADIUS * angle.sin()),
                                      int(RADIUS * angle.cos())}, 0};
    const RouteLink link{end, origin, projection};

    gradients[i] = polars.CanGlide(link)
      ? polars.CalcVHeight(link) * link.inv_d
      : 0;
    if (gradients[i] > 0)
      best = std::min(best, gradients[i]);
  }
}

double
GlideGradient::CalcLoss(const GeoVector &vector) const noexcept
{
  const double direction = ROUTEPOLAR_POINTS *
    (vector.bearing.AsBearing() / Angle::FullCircle());
  const auto i = std::lround(direction - FIRST_DIRECTION +
                             ROUTEPOLAR_POINTS) % ROUTEPOLAR_POINTS;
  return gradients[i] > 0
    ? vector.distance * gradients[i]
    : std::numeric_limits<double>::infinity();
}

double
GlideGradient::CalcLoss(const GeoPoint &from,
                        const GeoPoint &to) const noexcept
{
  return CalcLoss(from.DistanceBearingS(to));
}
