// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "ui/canvas/Color.hpp"
#include "ui/canvas/Brush.hpp"
#include "ui/canvas/Pen.hpp"
#include "Screen/Layout.hpp"

class Font;

struct ButtonLook {
  const Font *font;

  struct StateLook {
    Color foreground_color;
    Brush foreground_brush;

    Color background_color;
    Pen light_border_pen, dark_border_pen;
    Brush light_border_brush, dark_border_brush;

    /** The outline of a flat button (the dark border colour). */
    Color border_color;

    void CreateBorder(Color light, Color dark) {
      border_color = dark;
      light_border_pen.Create(Layout::ScaleFinePenWidth(1), light);
      light_border_brush.Create(light);
      dark_border_pen.Create(Layout::ScaleFinePenWidth(1), dark);
      dark_border_brush.Create(dark);
    }
  } standard, selected, focused;

  /**
   * Draw buttons flat, as rounded cards with a thin outline, instead
   * of the bevelled 3D frame.
   */
  bool flat = false;

  /**
   * The colour around the round corners of a flat button: the
   * background of the dialog.  Only used without OpenGL, where the
   * parent window does not show through.
   */
  Color flat_background_color = COLOR_WHITE;

  struct {
    Color color;
    Brush brush;
  } disabled;

  void Initialise(const Font &_font, bool dark_mode = false);
};
