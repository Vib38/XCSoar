// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project
#include "AirspaceRendererSettings.hpp"
#include "Asset.hpp"

/* softer than the pure colours, on the pale relief of XCSoar Lite;
   green is left to the fields within reach */
static constexpr RGB8Color LITE_RED{0xdc, 0x26, 0x26};
static constexpr RGB8Color LITE_BLUE{0x1d, 0x4e, 0xd8};
static constexpr RGB8Color LITE_TEAL{0x0e, 0x7c, 0x86};

void
AirspaceClassRendererSettings::SetDefaults()
{
  display = true;
  border_color = LITE_RED;
  fill_color = LITE_RED;
  border_width = 1;
  fill_mode = FillMode::PADDING;
}

void
AirspaceRendererSettings::SetDefaults()
{
  enable = true;
  black_outline = false;
  altitude_mode = AirspaceDisplayMode::ALLON;
  clip_altitude = 1000;

  fill_mode = FillMode::DEFAULT;
  label_selection = LabelSelection::NONE;
  show_notam_labels = true;

  for (auto it = classes; it != classes + AIRSPACECLASSCOUNT; ++it)
    it->SetDefaults();

  classes[CLASSG].display = false;

  classes[OTHER].SetColors(RGB8_MAGENTA);
  classes[RESTRICTED].SetColors(LITE_RED);
  classes[PROHIBITED].SetColors(LITE_RED);
  classes[DANGER].SetColors(LITE_RED);
  classes[CLASSA].SetColors(LITE_RED);
  classes[CLASSB].SetColors(LITE_BLUE);
  classes[CLASSC].SetColors(LITE_BLUE);
  classes[CLASSD].SetColors(LITE_BLUE);
  classes[NOGLIDER].SetColors(LITE_RED);
  classes[CTR].SetColors(LITE_BLUE);
  classes[WAVE].SetColors(RGB8_YELLOW.Darken());
  classes[AATASK].SetColors(HasColors() ? RGB8_YELLOW : RGB8_MAGENTA);
  classes[CLASSE].SetColors(LITE_BLUE);
  classes[CLASSF].SetColors(LITE_BLUE);
  classes[TMZ].SetColors(RGB8_STEEL_BLUE);
  classes[CLASSG].SetColors(RGB8_GRAYISH_VIOLET);
  classes[MATZ].SetColors(RGB8_GRAYISH_VIOLET);
  classes[RMZ].SetColors(RGB8_STEEL_BLUE);
  classes[UNCLASSIFIED].SetColors(RGB8_MAGENTA.Darken());
  classes[TMA].SetColors(LITE_BLUE);
  classes[TRA].SetColors(LITE_RED);
  classes[TSA].SetColors(LITE_RED);
  classes[FIR].SetColors(RGB8_GRAYISH_VIOLET);
  classes[UIR].SetColors(RGB8_GRAYISH_VIOLET);
  classes[ADIZ].SetColors(LITE_RED);
  classes[ATZ].SetColors(RGB8_GRAYISH_VIOLET);
  classes[AWY].SetColors(LITE_BLUE);
  classes[MTR].SetColors(RGB8_LIGHT_GRAY);
  classes[ALERT].SetColors(RGB8_DARK_GRAY);
  classes[WARNING].SetColors(RGB8_DARK_GRAY);
  classes[PROTECTED].SetColors(RGB8_GREEN.Darken());
  classes[HTZ].SetColors(RGB8_GREEN.Darken());
  classes[GLIDING_SECTOR].SetColors(LITE_TEAL);
  classes[TRP].SetColors(LITE_RED);
  classes[TIZ].SetColors(RGB8_DARK_GRAY);
  classes[TIA].SetColors(RGB8_DARK_GRAY);
  classes[MTA].SetColors(RGB8_DARK_GRAY);
  classes[CTA].SetColors(RGB8_GRAYISH_VIOLET);
  classes[ACC_SECTOR].SetColors(RGB8_GRAYISH_VIOLET);
  classes[AERIAL_SPORTING_RECREATIONAL].SetColors(RGB8_RED.Darken());
  classes[OVERFLIGHT_RESTRICTION].SetColors(LITE_RED);
  classes[MRT].SetColors(LITE_RED);
  classes[TFR].SetColors(LITE_RED);
  classes[VFR_SECTOR].SetColors(LITE_BLUE);
  classes[FIS_SECTOR].SetColors(LITE_BLUE);
  classes[LTA].SetColors(LITE_BLUE);
  classes[UTA].SetColors(LITE_BLUE);
  classes[NOTAM].SetColors(RGB8_GRAYISH_VIOLET);
}
