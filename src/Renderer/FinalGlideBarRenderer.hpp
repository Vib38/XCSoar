// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct PixelRect;
class Canvas;
struct DerivedInfo;
struct FinalGlideBarLook;
struct GlideSettings;

class FinalGlideBarRenderer {
  const FinalGlideBarLook &look;

public:
  explicit FinalGlideBarRenderer(const FinalGlideBarLook &_look)
    :look(_look) {}

  const FinalGlideBarLook &GetLook() const {
    return look;
  }

  /**
   * @param bottom_limit nothing is drawn below this y position
   */
  void Draw(Canvas &canvas, const PixelRect &rc,
            const DerivedInfo &calculated,
            const GlideSettings &glide_settings,
            const bool final_glide_bar_mc0_enabled,
            int bottom_limit) const;
};
