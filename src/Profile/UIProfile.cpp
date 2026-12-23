// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "UIProfile.hpp"
#include "Keys.hpp"
#include "Map.hpp"
#include "MapProfile.hpp"
#include "InfoBoxConfig.hpp"
#include "PageProfile.hpp"
#include "UnitsConfig.hpp"
#include "UISettings.hpp"
#include "LiteDefaults.hpp"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace Profile {
  static void Load(const ProfileMap &map, DisplaySettings &settings);
  static void Load(const ProfileMap &map, FormatSettings &settings);
  static void Load(const ProfileMap &map, VarioSettings &settings);
  static void Load(const ProfileMap &map, TrafficSettings &settings);
  static void Load(const ProfileMap &map, DialogSettings &settings);
  static void Load(const ProfileMap &map, SoundSettings &settings);
  static void Load(const ProfileMap &map, VarioSoundSettings &settings);
};

void
Profile::Load(const ProfileMap &map, DisplaySettings &settings)
{
#if !defined(_WIN32) && !defined(USE_X11)
  /* the window on a computer has the shape the user gives it; the
     orientation in the profile of a phone would turn its content */
  map.GetEnum(ProfileKeys::MapOrientation, settings.orientation);
#endif
  map.Get(ProfileKeys::CursorSize, settings.cursor_size);
  map.Get(ProfileKeys::CursorColorsInverted, settings.invert_cursor_colors);
  map.Get(ProfileKeys::FullScreen, settings.full_screen);
  map.Get(ProfileKeys::InfoBoxAreaStretch, settings.infobox_area_stretch);
  settings.infobox_area_stretch &= DisplaySettings::INFOBOX_AREA_STRETCH_ALL;
  map.GetEnum(ProfileKeys::StatusBar, settings.status_bar);
  map.GetEnum(ProfileKeys::DisplayType, settings.display_type);
}

void
Profile::Load(const ProfileMap &map, FormatSettings &settings)
{
  map.GetEnum(ProfileKeys::LatLonUnits, settings.coordinate_format);
  LoadUnits(map, settings.units);
}

void
Profile::Load(const ProfileMap &map, VarioSettings &settings)
{
  map.Get(ProfileKeys::AppGaugeVarioSpeedToFly, settings.show_speed_to_fly);
  map.Get(ProfileKeys::AppGaugeVarioAvgText, settings.show_average);
  map.Get(ProfileKeys::AppGaugeVarioMc, settings.show_mc);
  map.Get(ProfileKeys::AppGaugeVarioBugs, settings.show_bugs);
  map.Get(ProfileKeys::AppGaugeVarioBallast, settings.show_ballast);
  map.Get(ProfileKeys::AppGaugeVarioGross, settings.show_gross);
  map.Get(ProfileKeys::AppAveNeedle, settings.show_average_needle);
  map.Get(ProfileKeys::AppAveThermalNeedle, settings.show_thermal_average_needle);
}

void
Profile::Load(const ProfileMap &map, TrafficSettings &settings)
{
  map.Get(ProfileKeys::EnableFLARMGauge, settings.enable_gauge);
  map.Get(ProfileKeys::AutoCloseFlarmDialog, settings.auto_close_dialog);
  map.Get(ProfileKeys::FlarmAutoZoom, settings.auto_zoom);
  map.Get(ProfileKeys::FlarmNorthUp, settings.north_up);
  map.GetEnum(ProfileKeys::FlarmLocation, settings.gauge_location);
  map.Get(ProfileKeys::FlarmRadarZoom, settings.radar_zoom);
  map.Get(ProfileKeys::NoPositionTargetDistanceRing, settings.no_position_target_distance_ring);
  map.Get(ProfileKeys::FlarmSpokenAlerts, settings.spoken_alerts);
}

void
Profile::Load(const ProfileMap &map, DialogSettings &settings)
{
  map.GetEnum(ProfileKeys::AppTextInputStyle, settings.text_input_style);
  map.GetEnum(ProfileKeys::AppDialogTabStyle, settings.tab_style);

  /* XCSoar Lite has no expert mode: a setting is either visible or
     hidden.  UserLevel is ignored, or a profile of XCSoar would switch
     to menus without a way back. */
}

void
Profile::Load(const ProfileMap &map, VarioSoundSettings &settings)
{
  map.Get(ProfileKeys::SoundAudioVario, settings.enabled);
  map.Get(ProfileKeys::SoundVolume, settings.volume);
  map.GetEnum(ProfileKeys::VarioSoundSwitchingMode, settings.switching_mode);
  map.Get(ProfileKeys::VarioDeadBandEnabled, settings.dead_band_enabled);

  map.Get(ProfileKeys::VarioMinFrequency, settings.min_frequency);
  map.Get(ProfileKeys::VarioZeroFrequency, settings.zero_frequency);
  map.Get(ProfileKeys::VarioMaxFrequency, settings.max_frequency);

  map.Get(ProfileKeys::VarioMinPeriod, settings.min_period_ms);
  map.Get(ProfileKeys::VarioMaxPeriod, settings.max_period_ms);

  map.Get(ProfileKeys::VarioDeadBandMin, settings.min_dead);
  map.Get(ProfileKeys::VarioDeadBandMax, settings.max_dead);
}

void
Profile::Load(const ProfileMap &map, SoundSettings &settings)
{
  map.Get(ProfileKeys::SoundTask, settings.sound_task_enabled);
  map.Get(ProfileKeys::SoundModes, settings.sound_modes_enabled);
  map.Get(ProfileKeys::SoundDeadband, settings.sound_deadband);

  map.Get(ProfileKeys::MasterAudioVolume, settings.master_volume);

  Load(map, settings.vario);
}

/**
 * What XCSoar Lite looks like is not up to the profile: these settings
 * have no switch in its menu, and a profile that comes from XCSoar
 * would otherwise hide the buttons, change the size of the symbols or
 * bring back pages, with no way for the pilot to undo it.
 */
static constexpr std::string_view fixed_look_keys[] = {
  ProfileKeys::ShowMenuButton,
  ProfileKeys::ShowZoomButton,
  ProfileKeys::CustomDPI,
  ProfileKeys::ViewingDistance,
  ProfileKeys::AppDialogTabStyle,
  ProfileKeys::AppStatusMessageAlignment,
  ProfileKeys::AppInfoBoxColors,
  ProfileKeys::AppInfoBoxBorder,
  ProfileKeys::InfoBoxTitleScale,
  ProfileKeys::InfoBoxAreaStretch,
  ProfileKeys::StatusBar,
  ProfileKeys::MapShiftBias,
  ProfileKeys::GliderScreenPosition,
  ProfileKeys::PagesDistinctZoom,
  ProfileKeys::TerrainRamp,
  ProfileKeys::SlopeShadingType,
  ProfileKeys::TerrainContrast,
  ProfileKeys::TerrainBrightness,
  ProfileKeys::TerrainContours,
  ProfileKeys::DisplayTrackBearing,
  ProfileKeys::FadeTraffic,
  ProfileKeys::SnailTrail,
  ProfileKeys::TrailDrift,
  ProfileKeys::SnailType,
  ProfileKeys::SnailWidthScale,
  ProfileKeys::AircraftSymbol,
  ProfileKeys::WindArrowStyle,
  ProfileKeys::DistanceRingsEnabled,
  ProfileKeys::WaypointLabelSelection,
  ProfileKeys::WaypointLabelStyle,
  ProfileKeys::MapWaypointIconScale,
  ProfileKeys::AppIndLandable,
  ProfileKeys::AppUseSWLandablesRendering,
  ProfileKeys::AppLandableRenderingScale,
  ProfileKeys::AppScaleRunwayLength,
  ProfileKeys::EnableVarioBar,
  ProfileKeys::FinalGlideBarDisplayMode,
  ProfileKeys::EnableFinalGlideBarMC0,
  ProfileKeys::UseFinalGlideDisplayMode,
  ProfileKeys::Show95PercentRuleHelpers,
  ProfileKeys::DetourCostMarker,
};

[[gnu::pure]]
static bool
IsFixedLook(std::string_view key) noexcept
{
  /* "Page0Layout" etc. */
  if (key.size() > 5 && key.starts_with("Page") &&
      key[4] >= '0' && key[4] <= '9')
    return true;

  return std::find(std::begin(fixed_look_keys), std::end(fixed_look_keys),
                   key) != std::end(fixed_look_keys);
}

/**
 * The profile, with the look of XCSoar Lite.  The profile itself
 * remains as it is, because XCSoar may be using it, too.
 */
static ProfileMap
WithLiteLook(const ProfileMap &src) noexcept
{
  ProfileMap map;
  for (const auto &[key, value] : src)
    if (!IsFixedLook(key))
      map.Set(key, value.c_str());

  for (const auto &i : lite_profile_defaults)
    if (IsFixedLook(i.key))
      map.Set(i.key, i.value);

  return map;
}

void
Profile::Load(const ProfileMap &profile, UISettings &settings)
{
  const ProfileMap map = WithLiteLook(profile);

  Load(map, settings.display);

  map.Get(ProfileKeys::MenuTimeout, settings.menu_timeout);

  map.Get(ProfileKeys::UIScale, settings.scale);
  if (settings.scale < 50 || settings.scale > 200)
    settings.scale = 100;

  const auto viewing_distance = settings.viewing_distance;
  if (!map.GetEnum(ProfileKeys::ViewingDistance, settings.viewing_distance) ||
      unsigned(settings.viewing_distance) >
      unsigned(Layout::ViewingDistance::PANEL))
    settings.viewing_distance = viewing_distance;

  map.Get(ProfileKeys::CustomDPI, settings.custom_dpi);
  if (settings.custom_dpi < 120 || settings.custom_dpi > 520)
    settings.custom_dpi = 0;

  /* Migrate old data if TA enabled */
  /* XCSoar Lite has no thermal assistant on the map, whatever the
     profile says */
  settings.thermal_assistant_position =
    UISettings::ThermalAssistantPosition::OFF;
  map.Get(ProfileKeys::AirspaceWarningDialog, settings.enable_airspace_warning_dialog);

  map.GetEnum(ProfileKeys::AppStatusMessageAlignment, settings.popup_message_position);

  map.GetEnum(ProfileKeys::HapticFeedback, settings.haptic_feedback);

  map.Get(ProfileKeys::ShowZoomButton, settings.show_zoom_button);
  map.Get(ProfileKeys::ShowMenuButton, settings.show_menu_button);
  map.Get(ProfileKeys::MacCreadySTFIAS, settings.maccready_stf_ias);

  if (!map.GetEnum(ProfileKeys::DarkMode, settings.dark_mode)) {
    /* migrate the old AppInverseInfoBox setting */
    bool inverse;
    if (map.Get(ProfileKeys::AppInverseInfoBox, inverse))
      settings.dark_mode = inverse
        ? UISettings::DarkMode::ON
        : UISettings::DarkMode::OFF;
  }

  /* XCSoar Lite has only a light mode */
  settings.dark_mode = UISettings::DarkMode::OFF;

  Load(map, settings.format);
  Load(map, settings.map);
  Load(map, settings.info_boxes);
  settings.info_boxes.theme = InfoBoxSettings::Theme::LIGHT;
  Load(map, settings.vario);
  Load(map, settings.traffic);
  Load(map, settings.pages);
  Load(map, settings.dialog);
  Load(map, settings.sound);
}
