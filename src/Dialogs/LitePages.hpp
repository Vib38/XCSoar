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
 * The "Landables" page of the XCSoar Lite menu: the alternates with
 * their arrival heights, all or only those within reach, and a sheet
 * for each.
 */
void
ShowLiteLandablesPage() noexcept;

/**
 * The "Task" page of the XCSoar Lite menu: the current task, its
 * points, the saved tasks.
 */
void
ShowLiteTaskPage() noexcept;

/**
 * Every function of @p menu as a list of cards that scrolls.
 *
 * @return the event of the chosen function, or -1
 */
int
ShowLiteFunctionList(const Menu &menu) noexcept;
