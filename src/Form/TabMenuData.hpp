// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Renderer/LiteTileRenderer.hpp"

#include <memory>

class Widget;

struct TabMenuPage {
  const char *menu_caption;

  std::unique_ptr<Widget> (*Load)();

  /** Called when building the menu; an unavailable page is omitted. */
  bool (*IsAvailable)() = nullptr;

  /** XCSoar Lite: for the menu without groups */
  LiteIcon icon = LiteIcon::NONE;
};

struct TabMenuGroup {
  const char *caption;

  const TabMenuPage *pages;
};
