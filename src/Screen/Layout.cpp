// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Screen/Layout.hpp"
#include "ui/dim/Size.hpp"
#include "ui/display/Display.hpp"
#include "Hardware/DisplayDPI.hpp"
#include "Asset.hpp"

#include <algorithm>

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

namespace Layout {

bool landscape = false;
bool small_screen = false;
unsigned min_screen_pixels = 512;
unsigned scale = 1;
unsigned scale_1024 = 1024;
unsigned pen_width_scale = 1024;
unsigned fine_pen_width_scale = 1024;
unsigned vdpi = 72;
unsigned pt_scale = 1024;
unsigned vpt_scale = 1024;
unsigned font_scale = 1024;
unsigned text_padding = 2;
unsigned minimum_control_height = 20, maximum_control_height = 44;
unsigned hit_radius = 10;

/**
 * Short edge under 3.2 inches (16/5).  size * 5 < dpi * 16.
 */
static constexpr bool
IsSmallScreen(unsigned size, unsigned dpi) noexcept
{
  return size * 5 < dpi * 16;
}

/**
 * Is the short edge under 3.2 inches?
 * A square uses the height and the y DPI.
 */
static constexpr bool
IsSmallScreen(unsigned width, unsigned height,
              unsigned x_dpi, unsigned y_dpi) noexcept
{
  return width < height
    ? IsSmallScreen(width, x_dpi)
    : IsSmallScreen(height, y_dpi);
}

static constexpr bool
IsSmallScreen(PixelSize size, UnsignedPoint2D dpi) noexcept
{
  return IsSmallScreen(size.width, size.height, dpi.x, dpi.y);
}

static constexpr bool
UseCloseView(PixelSize size, UnsignedPoint2D dpi,
             ViewingDistance viewing_distance) noexcept
{
  switch (viewing_distance) {
  case ViewingDistance::HANDHELD:
    return true;

  case ViewingDistance::PANEL:
    return false;

  case ViewingDistance::AUTO:
  case ViewingDistance::COUNT:
    break;
  }

  return IsSmallScreen(size, dpi);
}

[[gnu::pure]]
static PixelSize
GetDisplaySize([[maybe_unused]] const UI::Display &display,
               [[maybe_unused]] PixelSize fallback) noexcept
{
#if defined(USE_X11) || defined(USE_WAYLAND) || defined(MESA_KMS)
  const auto size = Display::GetSizeForDPI(display);
  if (size.width > 0 && size.height > 0)
    return size;
#endif
  return fallback;
}

static void
Apply(PixelSize new_size, UnsignedPoint2D dpi,
      unsigned ui_scale, bool has_touch,
      bool is_small_screen) noexcept
{
  const unsigned width = new_size.width, height = new_size.height;

  min_screen_pixels = std::min(width, height);
  landscape = width > height;
  const bool square = width == height;

  if constexpr (!ScaleSupported())
    return;

  small_screen = is_small_screen;

  const auto SmallScreenAdjust = [is_small_screen](unsigned value) constexpr noexcept {
    if (is_small_screen)
      /* small screens (on portable devices) use a smaller font because
         the viewing distance is usually smaller */
      value =  value * 2 / 3;
    return value;
  };

  // always start w/ shortest dimension
  // square should be shrunk
  scale_1024 = std::max(1024U, min_screen_pixels * 1024 / (square ? 320 : 240));
  scale = scale_1024 / 1024;

  vdpi = SmallScreenAdjust(dpi.y);

  pen_width_scale = std::max(1024u, dpi.x * 1024u / 80u);
  fine_pen_width_scale = std::max(1024u, dpi.x * 1024u / 160u);

  pt_scale = 1024 * dpi.y / 72;
  vpt_scale = SmallScreenAdjust(pt_scale);
  font_scale = SmallScreenAdjust(1024 * dpi.y * ui_scale / 72 / 100);

  text_padding = VptScale(2);

  minimum_control_height = std::min(FontScale(23),
                                    min_screen_pixels / 12);

  /* 30 pt is the row height. Touch only changes the hit radius. */
  maximum_control_height = std::max(PtScale(30), minimum_control_height);

  hit_radius = PtScale(has_touch ? 28 : 6);
}

void
Initialise(PixelSize new_size, UnsignedPoint2D dpi,
           unsigned ui_scale, bool has_touch,
           ViewingDistance viewing_distance) noexcept
{
  Apply(new_size, dpi, ui_scale, has_touch,
        UseCloseView(new_size, dpi, viewing_distance));
}

#if defined(_WIN32) || defined(USE_WAYLAND) || \
  (defined(USE_X11) && !defined(KOBO)) || \
  (defined(__APPLE__) && !TARGET_OS_IPHONE)
/* a window on a desktop computer */
#define LITE_WINDOW_IS_PHONE

/**
 * XCSoar Lite: a window on a computer shows what a phone would show,
 * only larger or smaller.  With the density of the monitor, the same
 * window would look different on each computer.
 *
 * The reference is a phone of 1080 x 2340 pixels with 420 dpi.
 */
[[gnu::const]]
static unsigned
GetPhoneDPI(PixelSize size) noexcept
{
  return std::max(std::min(size.width, size.height) * 420u / 1080u, 48u);
}
#endif

void
Initialise(const UI::Display &display, PixelSize new_size,
           unsigned ui_scale, unsigned custom_dpi,
           ViewingDistance viewing_distance) noexcept
{
#ifdef LITE_WINDOW_IS_PHONE
  if (custom_dpi == 0 && !Display::IsForcedDPI() &&
      new_size.width > 0 && new_size.height > 0) {
    const unsigned dpi = GetPhoneDPI(new_size);
    Apply(new_size, {dpi, dpi}, ui_scale, HasTouchScreen(), true);
    return;
  }
#endif

  const auto dpi = Display::GetDPI(display, custom_dpi);
  const auto size = GetDisplaySize(display, new_size);
  Apply(new_size, dpi, ui_scale, HasTouchScreen(),
        UseCloseView(size, dpi, viewing_distance));
}

} // namespace Layout
