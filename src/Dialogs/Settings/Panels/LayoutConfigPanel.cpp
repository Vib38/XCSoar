// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "LayoutConfigPanel.hpp"
#include "Form/DataField/Listener.hpp"
#include "Profile/Keys.hpp"
#include "Profile/Profile.hpp"
#include "Form/DataField/Enum.hpp"
#include "InfoBoxes/InfoBoxGeometryList.hpp"
#include "Interface.hpp"
#include "MainWindow.hpp"
#include "Language/Language.hpp"
#include "Widget/RowFormWidget.hpp"
#include "UIGlobals.hpp"
#include "Asset.hpp"
#include "Menu/ShowButton.hpp"
#include "util/Macros.hpp"

enum ControlIndex {
  DarkMode,
  UIScale,
  ViewingDistance,
  TabDialogStyle,
  SPACER_INFOBOX,
  AppInfoBoxGeom,
  InfoBoxTitleScale,
  AppInfoBoxColors,
  AppInfoBoxTheme,
  AppInfoBoxBorder,
  SPACER_MAP,
  AppStatusMessageAlignment,
  ShowZoomButton,
  ShowMenuButton,
};

static constexpr StaticEnumChoice viewing_distance_list[] = {
  { unsigned(Layout::ViewingDistance::AUTO), NC_("Setting", "Auto"),
    N_("Shrink type when the short edge is under 3.2 inches.") },
  { unsigned(Layout::ViewingDistance::HANDHELD), N_("Handheld"),
    N_("Always use the closer-view size.") },
  { unsigned(Layout::ViewingDistance::PANEL), N_("Panel"),
    N_("Keep full-size type, for a screen read at arm's length.") },
  nullptr
};

static_assert(ARRAY_SIZE(viewing_distance_list) ==
              unsigned(Layout::ViewingDistance::COUNT) + 1,
              "viewing_distance_list must match ViewingDistance::COUNT");

static constexpr StaticEnumChoice tabdialog_style_list[] = {
  { DialogSettings::TabStyle::Text, N_("Text"),
    N_("Show text on tabbed dialogs.") },
  { DialogSettings::TabStyle::Icon, N_("Icons"),
    N_("Show icons on tabbed dialogs.")},
  nullptr
};

static constexpr StaticEnumChoice popup_msg_position_list[] = {
  { UISettings::PopupMessagePosition::CENTER, N_("Center"),
    N_("Center the status message boxes.") },
  { UISettings::PopupMessagePosition::TOP_LEFT, N_("Top left"),
    N_("Show status message boxes in the top left corner.") },
  nullptr
};

static constexpr StaticEnumChoice infobox_border_list[] = {
  { InfoBoxSettings::BorderStyle::BOX,
    N_("Box"), N_("Draws boxes around each InfoBox.") },
  { InfoBoxSettings::BorderStyle::TAB,
    N_("Tab"), N_("Draws a tab at the top of the InfoBox across the title.") },
  { InfoBoxSettings::BorderStyle::SHADED,
    N_("Shaded"), nullptr /* TODO: help text */ },
  { InfoBoxSettings::BorderStyle::GLASS,
    N_("Glass"), nullptr /* TODO: help text */ },
  { InfoBoxSettings::BorderStyle::CARD,
    N_("Card"), N_("Only the name, centred, and a large value with its "
                   "unit. No comment line.") },
  nullptr
};

class LayoutConfigPanel final : public RowFormWidget, DataFieldListener {
  /** Geometry when this panel was opened; restored if Settings is cancelled. */
  InfoBoxSettings::Geometry original_geometry{};
  bool saved = false;

public:
  LayoutConfigPanel()
    :RowFormWidget(UIGlobals::GetDialogLook()) {}

  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override;
  void Unprepare() noexcept override;
  bool Leave() noexcept override;
  bool Save(bool &changed) noexcept override;

private:
  /* virtual methods from class DataFieldListener */
  void OnModified(DataField &df) noexcept override {
    /* the InfoBox editor is on the same page; it shall show the new
       layout */
    if (IsDataField(AppInfoBoxGeom, df))
      SaveValueEnum(AppInfoBoxGeom,
                    CommonInterface::SetUISettings().info_boxes.geometry);
  }
};

void
LayoutConfigPanel::Prepare(ContainerWindow &parent,
                           const PixelRect &rc) noexcept
{
  const UISettings &ui_settings = CommonInterface::GetUISettings();

  original_geometry = ui_settings.info_boxes.geometry;
  saved = false;

  RowFormWidget::Prepare(parent, rc);

  /* XCSoar Lite has only a light mode */
  AddDummy();

  AddInteger(_("Text size"),
             nullptr,
             "%d %%", "%d",
             UISettings::SCALE_MIN, UISettings::SCALE_MAX,
             UISettings::SCALE_STEP,
             ui_settings.scale);

  AddEnum(_("Viewing distance"),
          _("Auto shrinks type when the short edge is under 3.2 inches. "
            "Handheld always uses that closer size. Panel keeps "
            "full-size type."),
          viewing_distance_list,
          unsigned(ui_settings.viewing_distance));
  SetExpertRow(ViewingDistance);

  AddEnum(_("Tab dialog style"), nullptr,
          tabdialog_style_list, (unsigned)ui_settings.dialog.tab_style);
  SetExpertRow(TabDialogStyle);

  AddSpacer();

  AddEnum(_("InfoBoxes"),
          _("A list of possible InfoBox layouts. Do some trials to find the best for your screen size."),
          info_box_geometry_list, (unsigned)ui_settings.info_boxes.geometry,
          this);

  AddInteger(_("InfoBox title size"), _("Zoom factor for InfoBox title and comment text"),
             "%d %%", "%d", 50, 150, 5,
             ui_settings.info_boxes.scale_title_font);
  SetExpertRow(InfoBoxTitleScale);

  if (HasColors())
    AddBoolean(_("Colored InfoBoxes"),
               _("If true, certain InfoBoxes will have coloured text. For example, the active waypoint "
                 "InfoBox will be blue when the glider is above final glide."),
               ui_settings.info_boxes.use_colors);
  else
    AddDummy();
  SetExpertRow(AppInfoBoxColors);

  AddDummy();

  AddEnum(_("InfoBox border"), nullptr, infobox_border_list,
          unsigned(ui_settings.info_boxes.border_style));
  SetExpertRow(AppInfoBoxBorder);

  AddSpacer();
  SetExpertRow(SPACER_MAP);

  AddEnum(_("Message display"), nullptr,
          popup_msg_position_list,
          (unsigned)ui_settings.popup_message_position);
  SetExpertRow(AppStatusMessageAlignment);

  AddBoolean(_("Show Zoom button"), _("Show the Zoom button"),
             ui_settings.show_zoom_button);
  SetExpertRow(ShowZoomButton);
  AddBoolean(_("Show Menu button"), _("Show the Menu button"),
             ui_settings.show_menu_button);
  if (ui_settings.show_menu_button)
    /* a pilot without the button must be able to find it again */
    SetExpertRow(ShowMenuButton);

}

void
LayoutConfigPanel::Unprepare() noexcept
{
  if (!saved)
    CommonInterface::SetUISettings().info_boxes.geometry = original_geometry;

  RowFormWidget::Unprepare();
}

bool
LayoutConfigPanel::Leave() noexcept
{
  /* Switching to another settings page (still inside Configuration):
     copy geometry so InfoBox Sets can read settings.geometry. */
  SaveValueEnum(AppInfoBoxGeom,
                CommonInterface::SetUISettings().info_boxes.geometry);
  return true;
}

bool
LayoutConfigPanel::Save(bool &_changed) noexcept
{
  bool changed = false;

  UISettings &ui_settings = CommonInterface::SetUISettings();
  saved = true;

  if (SaveValueInteger(UIScale, ProfileKeys::UIScale,
                       ui_settings.scale)) {
    changed = true;
    if (CommonInterface::main_window != nullptr) {
      CommonInterface::main_window->Initialise();
      CommonInterface::main_window->ReinitialiseLook();
      CommonInterface::main_window->ReinitialiseLayout();
    }
  }

  if (SaveValueEnum(ViewingDistance, ProfileKeys::ViewingDistance,
                    ui_settings.viewing_distance)) {
    changed = true;
    if (CommonInterface::main_window != nullptr) {
      CommonInterface::main_window->Initialise();
      CommonInterface::main_window->ReinitialiseLook();
      CommonInterface::main_window->ReinitialiseLayout();
    }
  }

  bool info_box_geometry_changed = false;

  /* Leave() may already have synced the DataField into ui_settings;
     re-base so SaveValueEnum still writes the profile when needed. */
  ui_settings.info_boxes.geometry = original_geometry;
  info_box_geometry_changed |=
    SaveValueEnum(AppInfoBoxGeom, ProfileKeys::InfoBoxGeometry,
                  ui_settings.info_boxes.geometry);
  info_box_geometry_changed |=
    SaveValueInteger(InfoBoxTitleScale, ProfileKeys::InfoBoxTitleScale,
                  ui_settings.info_boxes.scale_title_font);

  changed |= info_box_geometry_changed;

  changed |= SaveValueEnum(AppStatusMessageAlignment, ProfileKeys::AppStatusMessageAlignment,
                           ui_settings.popup_message_position);

  if (HasColors())
    changed |= SaveValue(AppInfoBoxColors, ProfileKeys::AppInfoBoxColors,
                         ui_settings.info_boxes.use_colors);

  changed |= SaveValueEnum(AppInfoBoxBorder, ProfileKeys::AppInfoBoxBorder,
                           ui_settings.info_boxes.border_style);

  bool overlay_buttons_changed = false;
  if (SaveValue(ShowZoomButton, ProfileKeys::ShowZoomButton,
                ui_settings.show_zoom_button))
    overlay_buttons_changed = changed = true;
  if (SaveValue(ShowMenuButton, ProfileKeys::ShowMenuButton,
                ui_settings.show_menu_button))
    overlay_buttons_changed = changed = true;
  if (overlay_buttons_changed)
    CommonInterface::main_window->ReinitialiseMapOverlayButtons();

  DialogSettings &dialog_settings = CommonInterface::SetUISettings().dialog;
  changed |= SaveValueEnum(TabDialogStyle, ProfileKeys::AppDialogTabStyle, dialog_settings.tab_style);

  if (info_box_geometry_changed)
    CommonInterface::main_window->ReinitialiseLayout();

  _changed |= changed;

  return true;
}

std::unique_ptr<Widget>
CreateLayoutConfigPanel()
{
  return std::make_unique<LayoutConfigPanel>();
}
