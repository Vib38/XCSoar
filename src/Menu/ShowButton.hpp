// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Form/Button.hpp"
#include "Dialogs/Task/PilotEvent.hpp"

struct ButtonLook;

#ifdef ANDROID
#include "ui/canvas/Bitmap.hpp"
#endif

/* map overlay "Menu" button (bottom right) */
class ShowMenuButton : public Button {
public:
  void Create(ContainerWindow &parent, const ButtonLook &look,
              const PixelRect &rc,
              WindowStyle style=WindowStyle()) noexcept;

protected:
  /* virtual methods from class ButtonWindow */
  bool OnClicked() noexcept override;
};

/* map overlay button which lets the map follow the aircraft again;
   visible only after the map was moved */
class ShowRecentreButton : public Button {
public:
  void Create(ContainerWindow &parent, const ButtonLook &look,
              const PixelRect &rc,
              WindowStyle style=WindowStyle()) noexcept;

  [[gnu::pure]]
  static PixelSize GetSize(const ButtonLook &look) noexcept;

protected:
  /* virtual methods from class ButtonWindow */
  bool OnClicked() noexcept override;
};

/* map overlay button which announces a pilot event (PEV) and then
   counts down to the start window; visible only before the start of a
   task which has such a window */
class ShowPilotEventButton : public Button {
  PilotEventStatus status;

public:
  void Create(ContainerWindow &parent, const PixelRect &rc,
              WindowStyle style=WindowStyle()) noexcept;

  const PilotEventStatus &GetStatus() const noexcept {
    return status;
  }

  void SetStatus(const PilotEventStatus &_status) noexcept {
    status = _status;
    Invalidate();
  }

  [[gnu::pure]]
  PixelSize GetSize() const noexcept;

protected:
  /* virtual methods from class ButtonWindow */
  bool OnClicked() noexcept override;
};

/* map overlay zoom button (+ or -) */
class ShowZoomButton : public Button {
public:
  enum class Sign {
    ZOOM_OUT,
    ZOOM_IN,
  };

  void Create(ContainerWindow &parent, const ButtonLook &look,
              const PixelRect &rc, Sign sign,
              WindowStyle style=WindowStyle()) noexcept;

protected:
  /* virtual methods from class ButtonWindow */
  bool OnClicked() noexcept override;

private:
  Sign sign;
};

#ifdef ANDROID
/* rotate screen button */
class ShowRotateButton : public Button {
  Bitmap bitmap;

public:
  void Create(ContainerWindow &parent, const PixelRect &rc,
              WindowStyle style=WindowStyle()) noexcept;

protected:
  /* virtual methods from class ButtonWindow */
  bool OnClicked() noexcept override;
};
#endif

/**
 * Is there room for the zoom buttons between the compass and the
 * "Menu" button?
 *
 * @param map_height the height of the map area
 * @param button_height the height of one button
 */
[[gnu::pure]]
bool
HasRoomForZoomButtons(unsigned map_height, unsigned button_height) noexcept;
