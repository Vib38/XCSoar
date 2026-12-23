// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Engine/Waypoint/Waypoint.hpp"
#include "Language/Language.hpp"

/**
 * The name of the waypoint for the screen.  The take-off point is
 * created with a fixed English name, which must not change because
 * XCSoar recognises the point by it.
 */
[[gnu::pure]]
inline const char *
GetWaypointDisplayName(const Waypoint &waypoint) noexcept
{
  return waypoint.name == "(takeoff)"
    ? C_("Waypoint name", "Take-off")
    : waypoint.name.c_str();
}
