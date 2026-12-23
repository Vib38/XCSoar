// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "WaypointRendererSettings.hpp"
#include "Profile/Keys.hpp"
#include "Profile/Map.hpp"

void
WaypointRendererSettings::LoadFromProfile(const ProfileMap &map) noexcept
{
  // NOTE: WaypointLabelSelection must be loaded after this code
  map.GetEnum(ProfileKeys::DisplayText, display_text_type);
  if (display_text_type == DisplayTextType::OBSOLETE_DONT_USE_NAMEIFINTASK) {
    // pref migration. The migrated value of DisplayTextType and
    // WaypointLabelSelection will not be written to the config file
    // unless the user explicitly changes the corresponding setting manually.
    // This requires ordering because a manually changed WaypointLabelSelection
    // may be overwritten by the following migration code.
    display_text_type = DisplayTextType::NAME;
    label_selection = LabelSelection::TASK;
  } else if (display_text_type == DisplayTextType::OBSOLETE_DONT_USE_NUMBER)
    display_text_type = DisplayTextType::NAME;

  // NOTE: DisplayTextType must be loaded before this code
  //       due to pref migration dependencies!
  map.GetEnum(ProfileKeys::WaypointLabelSelection, label_selection);
  map.GetEnum(ProfileKeys::WaypointArrivalHeightDisplay, arrival_height_display);
  map.GetEnum(ProfileKeys::WaypointLabelStyle, landable_render_mode);

  map.GetEnum(ProfileKeys::AppIndLandable, landable_style);
  map.Get(ProfileKeys::AppUseSWLandablesRendering, vector_landable_rendering);
  map.Get(ProfileKeys::AppScaleRunwayLength, scale_runway_length);
  map.Get(ProfileKeys::AppLandableRenderingScale, landable_rendering_scale);
  map.Get(ProfileKeys::MapWaypointIconScale, map_waypoint_icon_scale);
}
