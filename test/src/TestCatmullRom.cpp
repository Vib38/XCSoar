// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Math/CatmullRom.hpp"
#include "TestUtil.hpp"

static double
Sum(const CatmullRomSpline::Weights &w) noexcept
{
  return w.w0 + w.w1 + w.w2 + w.w3;
}

/** Evaluate the spline on one coordinate. */
static double
Evaluate(const CatmullRomSpline &spline, double t,
         double p0, double p1, double p2, double p3) noexcept
{
  const auto w = spline.At(t);
  return w.w0 * p0 + w.w1 * p1 + w.w2 * p2 + w.w3 * p3;
}

static void
TestEndpoints()
{
  const CatmullRomSpline spline(3, 7, 2);

  const auto start = spline.At(0);
  ok1(equals(start.w0, 0) && equals(start.w1, 1) &&
      equals(start.w2, 0) && equals(start.w3, 0));

  const auto end = spline.At(1);
  ok1(equals(end.w0, 0) && equals(end.w1, 0) &&
      equals(end.w2, 1) && equals(end.w3, 0));
}

static void
TestPartitionOfUnity()
{
  const CatmullRomSpline uneven(0.5, 40, 3);
  const CatmullRomSpline first(0, 5, 5);
  const CatmullRomSpline last(5, 5, 0);

  bool ok = true;
  for (unsigned i = 0; i <= 10; ++i) {
    const double t = i / 10.;
    ok = ok && equals(Sum(uneven.At(t)), 1) &&
      equals(Sum(first.At(t)), 1) && equals(Sum(last.At(t)), 1);
  }

  ok1(ok);
}

static void
TestEvenSpacing()
{
  /* with even spacing, the curve is the uniform Catmull-Rom one */
  const auto w = CatmullRomSpline(4, 4, 4).At(0.5);
  ok1(equals(w.w0, -0.0625));
  ok1(equals(w.w1, 0.5625));
  ok1(equals(w.w2, 0.5625));
  ok1(equals(w.w3, -0.0625));
}

static void
TestNoOvershoot()
{
  /* points on a line, the next one far away: the uniform spline would
     run past p2 and come back */
  const CatmullRomSpline spline(1, 1, 98);

  bool inside = true, monotonic = true;
  double previous = 1;
  for (unsigned i = 0; i <= 100; ++i) {
    const double x = Evaluate(spline, i / 100., 0, 1, 2, 100);
    inside = inside && x >= 1 - 1e-9 && x <= 2 + 1e-9;
    monotonic = monotonic && x >= previous - 1e-9;
    previous = x;
  }

  ok1(inside);
  ok1(monotonic);
}

static void
TestZeroLengthLeg()
{
  const CatmullRomSpline spline(5, 0, 5);
  ok1(equals(Evaluate(spline, 0.5, 0, 3, 3, 9), 3));
}

int
main()
{
  plan_tests(10);

  TestEndpoints();
  TestPartitionOfUnity();
  TestEvenSpacing();
  TestNoOvershoot();
  TestZeroLengthLeg();

  return exit_status();
}
