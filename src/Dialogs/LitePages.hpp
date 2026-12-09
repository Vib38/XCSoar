// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

class Menu;

/**
 * The "Display" page of the XCSoar Lite menu: switches for what the
 * map shows.
 */
void
ShowLiteDisplayPage() noexcept;

/**
 * The "Glider" page of the XCSoar Lite menu: the glider, ballast,
 * bugs, crew, QNH and MacCready.
 */
void
ShowLiteGliderPage() noexcept;

/**
 * Every function of @p menu as a list of cards that scrolls.
 *
 * @return the event of the chosen function, or -1
 */
int
ShowLiteFunctionList(const Menu &menu) noexcept;
