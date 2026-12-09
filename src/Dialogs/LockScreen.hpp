// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct PixelRect;

/**
 * Lock the screen until the "Touch to unlock" button is touched.
 *
 * @param map_rc the map area (without the InfoBoxes), in main window
 * coordinates; the button sits in a band along its bottom edge
 */
void
ShowLockBox(const PixelRect &map_rc) noexcept;
