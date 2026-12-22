// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "IconLook.hpp"
#include "Resources.hpp"

void
IconLook::Initialise()
{
  hBmpTabTask.LoadResource(IDB_TASK_ALL);
  hBmpTabWrench.LoadResource(IDB_WRENCH_ALL);
  hBmpTabSettings.LoadResource(IDB_SETTINGS_ALL);
  hBmpTabWeGlide.LoadResource(IDB_WEGLIDE_ALL);
  hBmpTabSoaringScoring.LoadResource(IDB_SOARINGSCORING_ALL);
  hBmpTabCalculator.LoadResource(IDB_CALCULATOR_ALL);

  hBmpTabFlight.LoadResource(IDB_GLOBE_ALL);
  hBmpTabSystem.LoadResource(IDB_DEVICE_ALL);
  hBmpTabRules.LoadResource(IDB_RULES_ALL);
  hBmpTabTimes.LoadResource(IDB_CLOCK_ALL);

  menu_points.LoadResource(IDB_LITE_POINTS_ALL);
  menu_tasks.LoadResource(IDB_LITE_TASKS_ALL);
  menu_glider.LoadResource(IDB_LITE_GLIDER_ALL);
  menu_devices.LoadResource(IDB_LITE_DEVICES_ALL);
  menu_settings.LoadResource(IDB_LITE_SETTINGS_ALL);
  menu_close.LoadResource(IDB_LITE_CLOSE_ALL);
  menu_quit.LoadResource(IDB_LITE_QUIT_ALL);
  menu_menus.LoadResource(IDB_LITE_MENUS_ALL);
}
