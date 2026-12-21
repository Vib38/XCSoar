// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Engine/Waypoint/Ptr.hpp"
#include "InfoBoxes/Content/Type.hpp"

struct GeoPoint;
struct InfoBoxPanel;
class Menu;

/**
 * The "Go to" page of the XCSoar Lite menu: the fields within reach,
 * a waypoint by name, or a point of the task.
 */
void
ShowLiteGotoPage() noexcept;

/**
 * A list of waypoints, the nearest to @p location first, with a
 * search by name.
 *
 * @return the chosen waypoint, or nullptr
 */
WaypointPtr
ShowLiteWaypointPicker(const GeoPoint &location) noexcept;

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
 * The "My flight" page of the XCSoar Lite menu: the statistics and
 * the barogram of the flight, send it, export the IGC files.
 */
void
ShowLiteFlightPage() noexcept;

/**
 * The "Settings" page of the XCSoar Lite menu: units, sounds, site
 * files, instruments, pilot, about, and the full configuration.
 */
void
ShowLiteSettingsPage() noexcept;

/**
 * The "Info" page of the XCSoar Lite menu: GPS status, FLARM
 * traffic, weather, help, and the status dialog.
 */
void
ShowLiteInfoPage() noexcept;

/**
 * Every function of @p menu as a list of cards that scrolls.
 *
 * @return the event of the chosen function, or -1
 */
int
ShowLiteFunctionList(const Menu &menu) noexcept;

/**
 * Every function of the "RemoteStick" menu, by theme; runs the chosen
 * one.
 */
void
ShowLiteAllFunctions() noexcept;

/**
 * Does this InfoBox show a value of the next waypoint?  Its page has
 * a link to the details of that waypoint.
 */
[[gnu::const]]
bool
IsLiteWaypointInfoBox(InfoBoxFactory::Type type) noexcept;

/**
 * The page of an InfoBox that was touched: its main setting, what it
 * shows, and another InfoBox for this place.
 *
 * @param id the slot
 * @param panels the further options of its content, or nullptr
 * @return true if the pilot asked for the details of the waypoint
 */
bool
ShowLiteInfoBoxPage(unsigned id, const InfoBoxPanel *panels) noexcept;
