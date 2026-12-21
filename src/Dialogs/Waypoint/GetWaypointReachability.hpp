// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Engine/Route/WaypointReachability.hpp"

struct Waypoint;
struct GlideResult;

/**
 * Reach for drawing a waypoint in a dialog, using the same
 * calculation as the map (current aircraft state and route planner
 * when available).
 */
[[nodiscard]]
WaypointReach
GetWaypointReach(const Waypoint &waypoint) noexcept;

/**
 * Reachability enum for drawing a waypoint icon in a dialog.
 */
[[nodiscard]]
inline WaypointReachability
GetWaypointReachability(const Waypoint &waypoint) noexcept
{
  return GetWaypointReach(waypoint).reachability;
}

/**
 * The arrival height of an alternate, as its lists show it: over the
 * terrain where the route planner knows it, otherwise straight, and
 * from the alternate's glide solution when there is no reach.
 */
[[nodiscard]]
double
GetAlternateArrivalHeight(const GlideResult &solution,
                          const WaypointReach &reach) noexcept;
