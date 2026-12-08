// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include <cmath>

/**
 * One piece of a centripetal Catmull-Rom spline (alpha 0.5) from p1 to
 * p2, written as weights of the four control points p0..p3.  The same
 * weights can be applied to any coordinates (screen or geographic).
 *
 * Unlike the uniform spline, the centripetal one neither overshoots
 * nor makes loops or cusps when the control points are unevenly
 * spaced.
 */
class CatmullRomSpline {
  /** Hermite tangents at p1 and p2, as weights of p0..p3. */
  double m1[4]{}, m2[4]{};

public:
  struct Weights {
    double w0, w1, w2, w3;
  };

  /**
   * @param l0 the distance from p0 to p1; 0 if p1 is the first point
   * @param l1 the distance from p1 to p2
   * @param l2 the distance from p2 to p3; 0 if p2 is the last point
   */
  CatmullRomSpline(double l0, double l1, double l2) noexcept {
    const double d0 = std::sqrt(l0);
    const double d1 = std::sqrt(l1);
    const double d2 = std::sqrt(l2);

    if (d1 <= 0)
      /* both tangents stay zero: a straight line */
      return;

    if (d0 > 0) {
      m1[0] = d1 * (1. / (d0 + d1) - 1. / d0);
      m1[1] = d1 * (1. / d0 - 1. / d1);
      m1[2] = d1 * (1. / d1 - 1. / (d0 + d1));
    } else {
      m1[1] = -0.5;
      m1[2] = 0.5;
    }

    if (d2 > 0) {
      m2[1] = d1 * (1. / (d1 + d2) - 1. / d1);
      m2[2] = d1 * (1. / d1 - 1. / d2);
      m2[3] = d1 * (1. / d2 - 1. / (d1 + d2));
    } else {
      m2[1] = -0.5;
      m2[2] = 0.5;
    }
  }

  /**
   * @param t the position on the piece, 0 at p1 and 1 at p2
   */
  [[gnu::pure]]
  Weights At(double t) const noexcept {
    const double t2 = t * t;
    const double t3 = t2 * t;
    const double h00 = 2 * t3 - 3 * t2 + 1;
    const double h10 = t3 - 2 * t2 + t;
    const double h01 = -2 * t3 + 3 * t2;
    const double h11 = t3 - t2;

    return {
      h10 * m1[0] + h11 * m2[0],
      h00 + h10 * m1[1] + h11 * m2[1],
      h01 + h10 * m1[2] + h11 * m2[2],
      h10 * m1[3] + h11 * m2[3],
    };
  }
};
