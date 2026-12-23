// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include <initializer_list>
#include <memory>

class Widget;

/**
 * One section of a settings page that is made of several panels.
 */
struct ConfigSection {
  /** untranslated; nullptr if the rows say it all */
  const char *title;

  std::unique_ptr<Widget> (*load)();

  /** nullptr if the section is always there */
  bool (*is_available)() = nullptr;
};

/**
 * XCSoar Lite: several configuration panels below each other on one
 * page, each with its title.  The panels are saved in this order.
 */
std::unique_ptr<Widget>
CreateConfigGroup(std::initializer_list<ConfigSection> sections);
