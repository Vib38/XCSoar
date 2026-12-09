// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Dialogs/LockScreen.hpp"
#include "Asset.hpp"
#include "Form/Button.hpp"
#include "Form/Form.hpp"
#include "Language/Language.hpp"
#include "Look/DialogLook.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/window/PaintWindow.hpp"
#include "ui/window/SingleWindow.hpp"
#include "UIGlobals.hpp"

#include <algorithm>
#include <memory>

namespace {

/** the slate of the Lite charter; opaque, so that the map's labels
    do not show through the band */
static constexpr Color COLOR_LOCK_BAND = Color(0x0f, 0x17, 0x2a);

/**
 * The dark band at the bottom of the locked screen.
 */
class LockBand final : public PaintWindow {
protected:
  void OnPaint(Canvas &canvas) noexcept override {
    if (!HasColors() || IsDithered()) {
      canvas.Clear(COLOR_WHITE);
      canvas.DrawOutlineRectangle(GetClientRect(), COLOR_BLACK);
      return;
    }

    canvas.Clear(COLOR_LOCK_BAND);
  }
};

/**
 * XCSoar Lite lock screen: the map stays visible, and every touch is
 * ignored except on the "Touch to unlock" button in a dark band at
 * the bottom.
 */
/**
 * The band along the bottom of the map; the InfoBoxes below stay
 * readable.
 */
static PixelRect
GetBandRect(const PixelRect &map_rc) noexcept
{
  const unsigned height =
    std::max(Layout::Scale(64u), Layout::GetMinimumControlHeight() * 3 / 2);
  PixelRect rc = map_rc;
  rc.top = std::max(rc.top, rc.bottom - int(height));
  return rc;
}

class LockForm final : public WndForm {
  LockBand band;
  std::unique_ptr<Button> button;

public:
  LockForm(UI::SingleWindow &main_window, const DialogLook &look,
           const PixelRect &rc, const PixelRect &band_rc) noexcept
    :WndForm(look)
  {
    WndForm::Create(main_window, rc);

#ifdef ENABLE_OPENGL
    if (HasColors() && !IsDithered()) {
      /* the map shows through, except under the band */
      client_area.SetBackgroundColor(Color(0, 0, 0, 0));
      SetTransparent();
    }
#endif

    const unsigned button_height = std::max(Layout::Scale(44u),
                                            Layout::GetMinimumControlHeight());
    const int margin = Layout::Scale(16);
    const PixelRect button_rc{
      band_rc.left + margin,
      band_rc.GetCenter().y - int(button_height) / 2,
      band_rc.right - margin,
      band_rc.GetCenter().y + int(button_height) / 2,
    };

    /* the button first, so it is drawn above the band */
    WindowStyle button_style;
    button_style.TabStop();
    button = std::make_unique<Button>(
      client_area, button_rc, button_style,
      std::make_unique<LiteTileRenderer>(look.bold_font,
                                         C_("Lite menu", "Touch to unlock"),
                                         LiteIcon::LOCK, COLOR_WHITE,
                                         LiteTileRenderer::Style::DARK,
                                         true),
      MakeModalResultCallback(mrOK));

    band.Create(client_area, band_rc);
  }
};

} // anonymous namespace

void
ShowLockBox(const PixelRect &map_rc) noexcept
{
  auto &main_window = UIGlobals::GetMainWindow();
  const PixelRect band_rc = GetBandRect(map_rc);

#ifdef ENABLE_OPENGL
  /* the whole screen: touches on the map are caught here */
  const PixelRect rc = main_window.GetClientRect();
#else
  /* without OpenGL the dialog hides what is below it: only the band */
  const PixelRect rc = band_rc;
#endif

  /* the band in the dialog's own coordinates */
  PixelRect local_band = band_rc;
  local_band.Offset(-rc.left, -rc.top);

  LockForm form(main_window, UIGlobals::GetDialogLook(), rc, local_band);
  form.ShowModal();
}
