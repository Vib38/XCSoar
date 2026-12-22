// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Glue.hpp"
#include "ButtonLabel.hpp"
#include "MenuBar.hpp"
#include "MenuData.hpp"

#include <string_view>

using std::string_view_literals::operator""sv;

/**
 * The icon for an item of the XCSoar Lite menu, by its label in the
 * input file.
 */
[[gnu::pure]]
static LiteIcon
GetItemIcon(const char *label) noexcept
{
  static constexpr struct {
    std::string_view label;
    LiteIcon icon;
  } icons[] = {
    { "Close"sv, LiteIcon::CROSS },
    { "Prepare\nthe flight"sv, LiteIcon::CHECK },
    { "Settings"sv, LiteIcon::GEAR },
    { "Quit"sv, LiteIcon::BACK },
    { "All\nmenus"sv, LiteIcon::GRID },
    { "Where\nto land"sv, LiteIcon::LANDABLE },
    { "Go to"sv, LiteIcon::GO },
    { "My task"sv, LiteIcon::TASK },
    { "Airspaces"sv, LiteIcon::EYE },
    { "My glider"sv, LiteIcon::GLIDER },
    { "FLARM\nvario, GPS"sv, LiteIcon::PLUG },
  };

  if (label == nullptr)
    return LiteIcon::NONE;

  std::string_view s{label};
  s = s.substr(0, s.find("$("));

  for (const auto &i : icons)
    if (i.label == s)
      return i.icon;

  return LiteIcon::NONE;
}

namespace MenuGlue {

void
SetLabelText(MenuBar &bar, unsigned index,
             const char *text, unsigned event, LiteIcon icon) noexcept
{
  char buffer[100];
  const auto expanded = ButtonLabel::Expand(text, std::span{buffer});
  if (expanded.visible)
    bar.ShowButton(index, expanded.enabled, expanded.text, event,
                   icon);
  else
    bar.HideButton(index);
}

void
Set(MenuBar &bar, const Menu &menu, const Menu *overlay, bool full) noexcept
{
  /* only the Lite menu has icons; the menus of XCSoar share some of
     its labels */
  const bool icons = GetItemIcon(menu[5].label) == LiteIcon::LANDABLE;

  for (unsigned i = 0; i < menu.MAX_ITEMS; ++i) {
    const MenuItem &item = overlay != nullptr && (*overlay)[i].IsDefined()
      ? (*overlay)[i]
      : menu[i];

    if (full || item.IsDynamic())
      SetLabelText(bar, i, item.label, item.event,
                   icons ? GetItemIcon(item.label) : LiteIcon::NONE);
  }
}

} // namespace MenuGlue
