// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "net/http/Features.hpp"

#ifdef HAVE_DOWNLOAD_MANAGER

#include "system/Path.hpp"

#include <vector>

/**
 * The files the pilot chose and that are now on this device.
 */
struct RegionFiles {
  AllocatedPath map = nullptr;
  std::vector<AllocatedPath> waypoints, airspaces;

  bool empty() const noexcept {
    return map == nullptr && waypoints.empty() && airspaces.empty();
  }
};

/**
 * Ask for the country the pilot flies in, propose its map, waypoints
 * and airspaces, and download them.  Nothing is configured: that is up
 * to the caller.
 *
 * @param later set to true if the pilot chose to do this later
 */
RegionFiles
ShowRegionDialog(bool &later);

/**
 * On a device without any map, waypoint or airspace file, ask for the
 * region and configure what was downloaded.
 *
 * @return true if a map was configured
 */
bool
ShowFirstRegionDialog();

#endif
