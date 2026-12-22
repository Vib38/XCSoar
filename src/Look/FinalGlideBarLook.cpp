// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "FinalGlideBarLook.hpp"
#include "Screen/Layout.hpp"
#include "Look/Colors.hpp"
#include "Asset.hpp"
#include "Resources.hpp"

void
FinalGlideBarLook::Initialise(const Font &_font)
{
  /* XCSoar Lite: opaque bars straight on the map.  Red is danger,
     amber caution (a landable field is still reachable), green OK;
     the bar at MacCready 0 is a lighter tint of the same colour */
  const Color above(0x16, 0xa3, 0x4a), above_mc0(0x86, 0xef, 0xac);
  const Color below(0xdc, 0x26, 0x26), below_mc0(0xfc, 0xa5, 0xa5);
  const Color landable(0xd9, 0x77, 0x06), landable_mc0(0xfc, 0xd3, 0x4d);

  brush_below.Create(below);
  brush_below_mc0.Create(below_mc0);
  pen_below.Create(Layout::ScalePenWidth(1),
                   HasColors() ? DarkColor(below) : COLOR_BLACK);

  brush_below_landable.Create(landable);
  brush_below_landable_mc0.Create(landable_mc0);
  pen_below_landable.Create(Layout::ScalePenWidth(1),
                            HasColors() ? DarkColor(landable) : COLOR_BLACK);

  brush_above.Create(above);
  brush_above_mc0.Create(above_mc0);
  pen_above.Create(Layout::ScalePenWidth(1),
                   HasColors() ? DarkColor(above) : COLOR_BLACK);

  cross_icon.LoadResource(IDB_TERRAINWARNING_ALL);

  font = &_font;
}
