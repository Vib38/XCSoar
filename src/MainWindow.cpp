// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project
#include "MainWindow.hpp"
#include "Renderer/MapScaleRenderer.hpp"
#include "MapWindow/GlueMapWindow.hpp"
#include "PopupMessage.hpp"
#include "InfoBoxes/InfoBoxManager.hpp"
#include "InfoBoxes/InfoBoxLayout.hpp"
#include "UIActions.hpp"
#include "PageActions.hpp"
#include "Input/InputEvents.hpp"
#include "Menu/MenuBar.hpp"
#include "Menu/Glue.hpp"
#include "ui/canvas/Features.hpp" // for DRAW_MOUSE_CURSOR
#include "Screen/Layout.hpp"
#include "Dialogs/Airspace/AirspaceWarningDialog.hpp"
#include "Audio/Sound.hpp"
#include "ProcessTimer.hpp"
#include "Gauge/GaugeFLARM.hpp"
#include "Gauge/GaugeThermalAssistant.hpp"
#include "Renderer/CompassRenderer.hpp"
#include "Gauge/GlueGaugeVario.hpp"
#include "Form/Form.hpp"
#include "Widget/Widget.hpp"
#include "Widget/WindowWidget.hpp"
#include "Look/GlobalFonts.hpp"
#include "Look/DefaultFonts.hpp"
#include "InfoBoxes/Border.hpp"
#include "Look/Look.hpp"
#include "Operation/PopupOperationEnvironment.hpp"
#include "Operation/PluggableOperationEnvironment.hpp"
#include "Device/MultipleDevices.hpp"
#include "ProgressGlue.hpp"
#include "UIState.hpp"
#include "DrawThread.hpp"
#include "UIReceiveBlackboard.hpp"
#include "UISettings.hpp"
#include "Interface.hpp"
#ifdef HAVE_TEXT_CACHE
#include "ui/canvas/custom/Cache.hpp"
#endif

#include <algorithm>
#include <utility>
#include "Components.hpp"
#include "BackendComponents.hpp"
#include "Storage/StorageManager.hpp"
#include "Storage/StorageEvents.hpp"

#ifdef USE_WINUSER
#include "Storage/win/WinHotplugForward.hpp"
#endif

#include "Task/ReceiveTask.hpp"
#include "Engine/Task/Ordered/OrderedTask.hpp"
#include "Dialogs/Task/TaskDialogs.hpp"
#include "ui/event/Globals.hpp"
#include "ui/event/Queue.hpp"

#ifdef ANDROID
#include "Android/Main.hpp"
#include "Android/NativeView.hpp"
#include "java/Global.hxx"
#endif

static constexpr unsigned separator_height = 2;

/**
 * Returns the InfoBox geometry of the currently active panel, falling
 * back to the global setting when the panel does not override it.
 */
[[gnu::pure]]
static InfoBoxSettings::Geometry
GetActiveInfoBoxGeometry() noexcept
{
  const InfoBoxSettings &settings = CommonInterface::GetUISettings().info_boxes;
  const unsigned panel_index = CommonInterface::GetUIState().panel_index;
  return settings.ResolveGeometry(settings.panels[panel_index]);
}

/** Size the dial and its labels to the gauge window. */
static void
FitVarioLook(Look &look, const InfoBoxLayout::Layout &layout) noexcept
{
  look.vario.ReinitialiseLayout(layout.vario.GetWidth(),
                               layout.control_size.width);
}

/**
 * The "Menu" button of XCSoar Lite sits in the bottom right corner,
 * within reach of the thumb.
 */
[[gnu::pure]]
PixelRect
MainWindow::GetShowMenuButtonRect(const PixelRect rc) noexcept
{
  /* flush with the corner: the button is small to the eye, but its
     touch area is a full control */
  const int size = std::max(int(Layout::GetMaximumControlHeight()),
                            2 * int(CompassRenderer::GetCenterInset()));
  return PixelRect(rc.right - size, rc.bottom - size, rc.right, rc.bottom);
}

PixelRect
MainWindow::GetShowRecentreButtonRect(const PixelRect rc) noexcept
{
  const PixelSize size = ShowRecentreButton::GetSize(look->dialog.button);
  const int left = rc.GetCenter().x - int(size.width) / 2;
  /* level with the "Menu" button */
  const int y = rc.bottom - int(CompassRenderer::GetCenterInset());
  const int top = y - int(size.height) / 2;
  return PixelRect(left, top, left + int(size.width),
                   top + int(size.height));
}

/**
 * The zoom buttons sit on top of the "Menu" button: "-" and above it
 * "+".
 */
[[gnu::pure]]
PixelRect
MainWindow::GetShowZoomButtonRect(const PixelRect rc,
                                  ShowZoomButton::Sign sign) noexcept
{
  PixelRect result = GetShowMenuButtonRect(rc);
  const int n = sign == ShowZoomButton::Sign::ZOOM_OUT ? 1 : 2;
  result.Offset(0, -n * int(result.GetHeight()));
  return result;
}

PixelRect
MainWindow::GetShowPilotEventButtonRect(const PixelRect rc) noexcept
{
  const PixelSize size = show_pilot_event_button->GetSize();
  const int y = GetShowZoomButtonRect(rc, ShowZoomButton::Sign::ZOOM_OUT)
    .GetCenter().y;
  const int top = y - int(size.height) / 2;
  return PixelRect(rc.left, top, rc.left + int(size.width),
                   top + int(size.height));
}

#ifdef ANDROID
[[gnu::pure]]
PixelRect
MainWindow::GetShowRotateButtonRect(const PixelRect rc) noexcept
{
  const unsigned padding = Layout::GetTextPadding();
  const unsigned size = Layout::GetMaximumControlHeight();
  const int left = rc.left + padding;
  const int right = left + size;
  const int top = rc.top + padding;
  const int bottom = top + size;

  return PixelRect(left, top, right, bottom);
}
#endif

[[gnu::pure]]
static PixelRect
GetTopWidgetRect(const PixelRect &rc, const Widget *top_widget) noexcept
{
  if (top_widget == nullptr) {
    /* no top widget: return empty rectangle, map uses the whole main
       area */
    PixelRect result = rc;
    result.bottom = result.top;
    return result;
  }

  const unsigned requested_height = top_widget->GetMinimumSize().height;
  unsigned height;
  if (requested_height > 0) {
    const unsigned max_height = rc.GetHeight() / 2;
    height = std::min(max_height, requested_height);
  } else {
    const unsigned recommended_height = rc.GetHeight() / 4;
    height = recommended_height;
  }

  PixelRect result = rc;
  result.bottom = result.top + height;
  return result;
}

[[gnu::pure]]
static PixelRect
GetBottomWidgetRect(const PixelRect &rc, const Widget *bottom_widget) noexcept
{
  if (bottom_widget == nullptr) {
    /* no bottom widget: return empty rectangle, map uses the whole
       main area */
    PixelRect result = rc;
    result.top = result.bottom;
    return result;
  }

  const unsigned requested_height = bottom_widget->GetMinimumSize().height;
  unsigned height;
  if (requested_height > 0) {
    /* a widget that knows its size must not be cut off; the airspace
       alert needs more than half of a low screen */
    const unsigned max_height = rc.GetHeight() * 2 / 3;
    height = std::min(max_height, requested_height);
  } else {
    const unsigned recommended_height = rc.GetHeight() / 3;
    height = recommended_height;
  }

  PixelRect result = rc;
  result.top = result.bottom - height;
  return result;
}

[[gnu::pure]]
static PixelRect
GetMapRectAbove(const PixelRect &rc, const PixelRect &bottom_rect) noexcept
{
  PixelRect result = rc;
  result.bottom = bottom_rect.top;
  if (bottom_rect.top < bottom_rect.bottom)
    result.bottom -= separator_height;
  return result;
}

[[gnu::pure]]
static PixelRect
GetMapRectBelow(const PixelRect &rc, const PixelRect &top_rect) noexcept
{
  PixelRect result = rc;
  result.top = top_rect.bottom;
  if (top_rect.top < top_rect.bottom)
    result.top += separator_height;
  return result;
}

/**
 * The screen edges the given area is kept clear of.  InfoBoxes at
 * those edges need a border, because they no longer end at the screen
 * border.
 */
[[gnu::pure]]
static unsigned
GetOuterBorder(const PixelRect &infobox_area_rc, const PixelRect &rc) noexcept
{
  unsigned border = 0;

  if (infobox_area_rc.top > rc.top)
    border |= BORDERTOP;
  if (infobox_area_rc.bottom < rc.bottom)
    border |= BORDERBOTTOM;
  if (infobox_area_rc.left > rc.left)
    border |= BORDERLEFT;
  if (infobox_area_rc.right < rc.right)
    border |= BORDERRIGHT;

  return border;
}

struct MapAreaLayout {
  PixelRect top, map, bottom_banner, bottom;
};

[[gnu::pure]]
static MapAreaLayout
CalculateMapAreaLayout(const PixelRect &main_rect,
                       const Widget *top_widget,
                       const Widget *bottom_banner_widget,
                       const Widget *bottom_widget) noexcept
{
  PixelRect rc = main_rect;

  const PixelRect top_rect = GetTopWidgetRect(rc, top_widget);
  rc = GetMapRectBelow(rc, top_rect);

  const PixelRect bottom_rect = GetBottomWidgetRect(rc, bottom_widget);
  rc = GetMapRectAbove(rc, bottom_rect);

  const PixelRect bottom_banner_rect =
    GetBottomWidgetRect(rc, bottom_banner_widget);
  const PixelRect map_rect = GetMapRectAbove(rc, bottom_banner_rect);

  return {top_rect, map_rect, bottom_banner_rect, bottom_rect};
}

PixelRect
MainWindow::GetInfoBoxAreaRect() const noexcept
{
  const PixelRect rc = GetClientRect();
  const PixelRect safe_rc = GetSafeAreaRect();
  const DisplaySettings &settings =
    CommonInterface::GetUISettings().display;

  unsigned edges = settings.infobox_area_stretch;
  if (settings.IsStatusBarVisible())
    /* the status bar overlays the top of the screen */
    edges &= ~unsigned(DisplaySettings::INFOBOX_AREA_STRETCH_TOP);

  /* unstretched edges stay in the safe area (cutout, system bars,
     rounded corners); a stretched edge uses the screen border */
  return {
    edges & DisplaySettings::INFOBOX_AREA_STRETCH_LEFT
      ? rc.left : std::max(rc.left, safe_rc.left),
    edges & DisplaySettings::INFOBOX_AREA_STRETCH_TOP
      ? rc.top : std::max(rc.top, safe_rc.top),
    edges & DisplaySettings::INFOBOX_AREA_STRETCH_RIGHT
      ? rc.right : std::min(rc.right, safe_rc.right),
    edges & DisplaySettings::INFOBOX_AREA_STRETCH_BOTTOM
      ? rc.bottom : std::min(rc.bottom, safe_rc.bottom),
  };
}

void
MainWindow::CheckSafeAreaChange() noexcept
{
  if (!IsRunning())
    return;

  const PixelRect rc = GetSafeAreaRect();
  if (rc.left == safe_area_rect.left && rc.top == safe_area_rect.top &&
      rc.right == safe_area_rect.right && rc.bottom == safe_area_rect.bottom)
    return;

  safe_area_rect = rc;

  /* iOS applies a status bar change to the safe area only after the
     next run loop iteration, so the layout that ApplyFullScreenSettings()
     triggered was calculated for the old one */
  OnResize(GetSize());
}

PixelRect
MainWindow::GetAreaStackRect() const noexcept
{
  if (FullScreen || area_stack_rect.left >= area_stack_rect.right ||
      area_stack_rect.top >= area_stack_rect.bottom)
    /* no InfoBoxes in the way (or no layout yet) */
    return GetInfoBoxAreaRect();

  return area_stack_rect;
}

PixelRect
MainWindow::GetHudRect() const noexcept
{
  if (hud_rect.left >= hud_rect.right || hud_rect.top >= hud_rect.bottom)
    /* no layout yet; nothing is in the way either */
    return GetAreaStackRect();

  return hud_rect;
}

PixelRect
MainWindow::GetPopupRect() const noexcept
{
  /* the HUD area may be stretched to the screen border, but text must
     not be hidden by the front camera */
  const PixelRect rc = GetHudRect(), safe_rc = GetSafeAreaRect();
  return {std::max(rc.left, safe_rc.left), std::max(rc.top, safe_rc.top),
          std::min(rc.right, safe_rc.right),
          std::min(rc.bottom, safe_rc.bottom)};
}

PixelRect
MainWindow::GetMapAreaRect() const noexcept
{
  if (map != nullptr)
    return map->GetPosition();

  return CalculateMapAreaLayout(GetMainRect(), top_widget,
                                bottom_banner_widget, bottom_widget).map;
}

PixelRect
MainWindow::GetBottomBannerRect() const noexcept
{
  assert(bottom_banner_widget != nullptr);

  if (HasDialog())
    return GetBottomWidgetRect(GetSafeAreaRect(), bottom_banner_widget);

  PixelRect available = GetAreaStackRect();
  if (HaveTopWidget())
    available = GetMapRectBelow(available,
                                GetTopWidgetRect(available, top_widget));
  if (HaveBottomWidget())
    available = GetMapRectAbove(available,
                                GetBottomWidgetRect(available, bottom_widget));

  return GetBottomWidgetRect(available, bottom_banner_widget);
}

void
MainWindow::BeginCoalesceMapLayout() noexcept
{
  if (coalesce_map_layout++ != 0)
    return;

  coalesce_map_redraw = map != nullptr;
  if (coalesce_map_redraw)
    map->BeginCoalesceFullRedraw();
}

void
MainWindow::EndCoalesceMapLayout() noexcept
{
  assert(coalesce_map_layout > 0);

  if (--coalesce_map_layout > 0)
    return;

  if (map_layout_pending) {
    map_layout_pending = false;
    LayoutMapArea();
    UpdateMapOverlayButtonLayout();

    /* the deferred LayoutMapArea() has only now computed the HUD
       rectangle; whoever asked for it has laid these out for the one
       from before */
    LayoutHudElements();
  }

  if (coalesce_map_redraw) {
    coalesce_map_redraw = false;
    if (map != nullptr)
      map->EndCoalesceFullRedraw();
  }
}

void
MainWindow::LayoutMapArea() noexcept
{
  if (map == nullptr)
    return;

  if (coalesce_map_layout > 0) {
    map_layout_pending = true;
    return;
  }

  PixelRect main_rect = GetMainRect();

  /* the top and bottom areas (cross section, airspace and NOTAM
     warnings) carry text and buttons, so they are laid out like the
     InfoBoxes: inside the safe area and clear of the InfoBoxes */
  const PixelRect area_stack_rc = GetAreaStackRect();

  /* measure the banner at the width it will use, so its height is
     final before the rest of the stack is placed */
  const bool banner_visible = HaveBottomBannerWidget() &&
    bottom_banner_widget->GetWindow().IsVisible();
  if (banner_visible)
    bottom_banner_widget->Move(GetBottomBannerRect());

  /* what the widgets leave over is where the HUD elements go */
  hud_rect = area_stack_rc;

  const PixelRect top_rect = GetTopWidgetRect(area_stack_rc, top_widget);
  if (HaveTopWidget()) {
    top_widget->Move(top_rect);
    hud_rect = GetMapRectBelow(hud_rect, top_rect);

    /* cut the map short only where it would end at the widget anyway;
       where it reaches further, it slides underneath and stays
       visible beyond the widget, like it does with the InfoBoxes */
    if (main_rect.top >= top_rect.top)
      main_rect = GetMapRectBelow(main_rect, top_rect);
  }

  const PixelRect bottom_rect =
    GetBottomWidgetRect(area_stack_rc, bottom_widget);
  if (HaveBottomWidget()) {
    bottom_widget->Move(bottom_rect);
    hud_rect = GetMapRectAbove(hud_rect, bottom_rect);

    if (main_rect.bottom <= bottom_rect.bottom)
      main_rect = GetMapRectAbove(main_rect, bottom_rect);
  }

  /* transient warnings sit above the configured bottom area, on the
     map and on a custom page.  While a dialog is open the banner is
     the dialog overlay and must not shorten the map. */
  PixelRect banner_rect{};
  if (bottom_banner_widget != nullptr && !HasDialog()) {
    PixelRect above_bottom = area_stack_rc;
    if (HaveTopWidget())
      above_bottom = GetMapRectBelow(above_bottom, top_rect);
    if (HaveBottomWidget())
      above_bottom = GetMapRectAbove(above_bottom, bottom_rect);

    banner_rect = GetBottomWidgetRect(above_bottom, bottom_banner_widget);
    if (bottom_banner_widget->GetWindow().IsVisible())
      bottom_banner_widget->Move(banner_rect);
    hud_rect = GetMapRectAbove(hud_rect, banner_rect);

    if (main_rect.bottom <= banner_rect.bottom)
      main_rect = GetMapRectAbove(main_rect, banner_rect);
  }

  map->Move(main_rect);
  if (widget != nullptr)
    widget->Move(hud_rect);

  if (banner_visible) {
    if (HasDialog()) {
      banner_rect = GetBottomWidgetRect(GetSafeAreaRect(),
                                        bottom_banner_widget);
      bottom_banner_widget->Move(banner_rect);
    }

    SetDialogOverlay(&bottom_banner_widget->GetWindow(),
                     banner_rect.GetHeight());
  } else
    SetDialogOverlay(nullptr);

  RaiseBottomBannerWidget();

  /* keep the HUD elements (compass, map scale, final glide bar, ...)
     inside it, even if the map extends beyond */
  const PixelRect map_rc = map->GetPosition();
  const PixelRect hud_rc = map_rc.Intersection(hud_rect);
  map->SetHudMargins(unsigned(std::max(0, hud_rc.left - map_rc.left)),
                     unsigned(std::max(0, hud_rc.top - map_rc.top)),
                     unsigned(std::max(0, map_rc.right - hud_rc.right)),
                     unsigned(std::max(0, map_rc.bottom - hud_rc.bottom)));
  map->SetSafeAreaTop(unsigned(std::max(0,
                                        GetSafeAreaRect().top - map_rc.top)));
}

void
MainWindow::LayoutHudElements() noexcept
{
  const PixelRect hud_rc = GetHudRect();

  if (widget != nullptr)
    widget->Move(hud_rc);

  /* the gauge positions that do not avoid the InfoBoxes are laid out
     in the InfoBox area, so that they end where the InfoBoxes end
     instead of sliding under the display cutout */
  const PixelRect infobox_area_rc = GetInfoBoxAreaRect();
  ReinitialiseLayout_flarm(infobox_area_rc, InfoBoxManager::layout);
  ReinitialiseLayoutTA(infobox_area_rc, InfoBoxManager::layout);

  if (popup != nullptr)
    popup->UpdateLayout(GetPopupRect());

  /* the menu buttons sit on the map, above and beside the InfoBoxes
     instead of covering them */
  if (menu_bar != nullptr)
    menu_bar->OnResize(hud_rc);
}

void
MainWindow::OnDialogChanged() noexcept
{
  if (!HaveBottomBannerWidget())
    return;

  LayoutMapArea();
  UpdateMapOverlayButtonLayout();
}

void
MainWindow::UpdateMapOverlayButtonLayout() noexcept
{
  const bool overlay_buttons_active =
    widget == nullptr && map != nullptr &&
    PageActions::AllowMapOverlayButtons();

  /* the HUD rectangle: clear of the InfoBoxes, the top and bottom
     areas, and the system UI.  The same area as the compass and the
     gesture label */
  const PixelRect button_rc = overlay_buttons_active
    ? map->GetPosition().Intersection(GetHudRect())
    : PixelRect{};

  if (show_menu_button != nullptr) {
    /* its place is taken by "Close" while the menu is open */
    const bool menu_active = overlay_buttons_active &&
      InputEvents::IsDefault();
    show_menu_button->SetVisible(menu_active);
    show_menu_button->SetEnabled(menu_active);
    if (overlay_buttons_active)
      show_menu_button->Move(GetShowMenuButtonRect(button_rc));
  }
  if (show_recentre_button != nullptr) {
    const bool visible = overlay_buttons_active && map->IsPanning() &&
      InputEvents::IsDefault();
    show_recentre_button->SetVisible(visible);
    show_recentre_button->SetEnabled(visible);
    if (visible)
      show_recentre_button->Move(GetShowRecentreButtonRect(button_rc));
  }

  /* on a very low map, e.g. above an airspace alert, the zoom buttons
     give way to the compass */
  const bool zoom_buttons_active = overlay_buttons_active &&
    /* the menu covers them only partly */
    InputEvents::IsDefault() &&
    HasRoomForZoomButtons(button_rc.GetHeight(),
                          GetShowMenuButtonRect(button_rc).GetHeight());
  if (show_zoom_out_button != nullptr) {
    show_zoom_out_button->SetVisible(zoom_buttons_active);
    show_zoom_out_button->SetEnabled(zoom_buttons_active);
    if (zoom_buttons_active)
      show_zoom_out_button->Move(GetShowZoomButtonRect(button_rc,
                                                       ShowZoomButton::Sign::ZOOM_OUT));
  }
  if (show_zoom_in_button != nullptr) {
    show_zoom_in_button->SetVisible(zoom_buttons_active);
    show_zoom_in_button->SetEnabled(zoom_buttons_active);
    if (zoom_buttons_active)
      show_zoom_in_button->Move(GetShowZoomButtonRect(button_rc,
                                                      ShowZoomButton::Sign::ZOOM_IN));
  }

  UpdatePilotEventButton();

#ifdef ANDROID
  if (show_rotate_button != nullptr && overlay_buttons_active)
    show_rotate_button->Move(GetShowRotateButtonRect(button_rc));
#endif

  if (map != nullptr) {
    map->SetTopRightMargin(0);

    /* keep the flight mode icon clear of the "Menu" button */
    PixelSize bottom_right{0, 0};
    if (overlay_buttons_active && show_menu_button != nullptr) {
      const PixelRect menu_rc = GetShowMenuButtonRect(button_rc);
      bottom_right = {
        unsigned(std::max(0, button_rc.right - menu_rc.left)),
        unsigned(std::max(0, button_rc.bottom - menu_rc.top)),
      };
    }
    map->SetBottomRightMargin(bottom_right);
  }

  /* Newly created overlay buttons are added after the map; keep the map
     underneath them (same as ReinitialiseLayout()). */
  if (overlay_buttons_active)
    map->BringToBottom();
}

void
MainWindow::UpdatePilotEventButton() noexcept
{
  if (show_pilot_event_button == nullptr)
    return;

  PilotEventStatus status{};
  PixelRect button_rc{};
  if (widget == nullptr && map != nullptr &&
      PageActions::AllowMapOverlayButtons() && InputEvents::IsDefault()) {
    button_rc = map->GetPosition().Intersection(GetHudRect());
    if (HasRoomForZoomButtons(button_rc.GetHeight(),
                              GetShowMenuButtonRect(button_rc).GetHeight()))
      status = GetPilotEventStatus();
  }

  const bool visible = status.state != PilotEventStatus::State::UNUSED;
  if (visible) {
    if (status != show_pilot_event_button->GetStatus())
      show_pilot_event_button->SetStatus(status);

    const PixelRect rc = GetShowPilotEventButtonRect(button_rc);
    const PixelRect old_rc = show_pilot_event_button->GetPosition();
    if (rc.GetTopLeft() != old_rc.GetTopLeft() ||
        rc.GetSize() != old_rc.GetSize())
      show_pilot_event_button->Move(rc);
  }

  if (visible != show_pilot_event_button->IsVisible()) {
    show_pilot_event_button->SetVisible(visible);
    show_pilot_event_button->SetEnabled(visible);
  }
}

void
MainWindow::ReinitialiseMapOverlayButtons() noexcept
{
  if (look == nullptr)
    return;

  const UISettings &settings = CommonInterface::GetUISettings();
  const PixelRect map_area_rect = GetMapAreaRect();

  if (settings.show_menu_button) {
    if (show_menu_button == nullptr) {
      show_menu_button = new ShowMenuButton();
      show_menu_button->Create(*this, look->dialog.button,
                                    GetShowMenuButtonRect(map_area_rect));
    }
    if (show_recentre_button == nullptr) {
      WindowStyle hidden;
      hidden.Hide();
      show_recentre_button = new ShowRecentreButton();
      show_recentre_button->Create(*this, look->dialog.button,
                                   GetShowRecentreButtonRect(map_area_rect),
                                   hidden);
    }
    if (show_pilot_event_button == nullptr) {
      WindowStyle hidden;
      hidden.Hide();
      show_pilot_event_button = new ShowPilotEventButton();
      show_pilot_event_button->Create(*this,
                                      GetShowMenuButtonRect(map_area_rect),
                                      hidden);
    }
  } else if (show_menu_button != nullptr) {
    delete show_pilot_event_button;
    show_pilot_event_button = nullptr;
    delete show_menu_button;
    show_menu_button = nullptr;
    delete show_recentre_button;
    show_recentre_button = nullptr;
  }

  /* the zoom buttons always come with the "Menu" button */
  if (settings.show_menu_button) {
    if (show_zoom_out_button == nullptr) {
      show_zoom_out_button = new ShowZoomButton();
      show_zoom_out_button->Create(*this, look->dialog.button,
                                   GetShowZoomButtonRect(map_area_rect,
                                                         ShowZoomButton::Sign::ZOOM_OUT),
                                   ShowZoomButton::Sign::ZOOM_OUT);
    }
    if (show_zoom_in_button == nullptr) {
      show_zoom_in_button = new ShowZoomButton();
      show_zoom_in_button->Create(*this, look->dialog.button,
                                  GetShowZoomButtonRect(map_area_rect,
                                                        ShowZoomButton::Sign::ZOOM_IN),
                                  ShowZoomButton::Sign::ZOOM_IN);
    }
  } else {
    delete show_zoom_out_button;
    show_zoom_out_button = nullptr;
    delete show_zoom_in_button;
    show_zoom_in_button = nullptr;
  }

  UpdateMapOverlayButtonLayout();
}

MainWindow::MainWindow(UI::Display &display) noexcept
  : SingleWindow(display) {}

/**
 * Destructor of the MainWindow-Class
 * @return
 */
MainWindow::~MainWindow() noexcept
{
  Destroy();
}

void
MainWindow::Create(PixelSize size, UI::TopWindowStyle style)
{
  SingleWindow::Create(title, size, style);
}

void
MainWindow::Initialise()
{
  Layout::Initialise(GetDisplay(), GetSize(),
                     CommonInterface::GetUISettings().GetPercentScale(),
                     CommonInterface::GetUISettings().custom_dpi,
                     CommonInterface::GetUISettings().viewing_distance);
#ifdef DRAW_MOUSE_CURSOR
  SetCursorSize(CommonInterface::GetDisplaySettings().cursor_size);
  SetCursorColorsInverted(CommonInterface::GetDisplaySettings().invert_cursor_colors);
#endif

  Fonts::Initialize();
#ifdef HAVE_TEXT_CACHE
  TextCache::Flush();
#endif

  if (look == nullptr)
    look = new Look();

  look->Initialise(Fonts::map);
}

void
MainWindow::InitialiseConfigured()
{
  /* Reload fonts after Display type, Text size, and DPI are known.
     The first Initialise() ran before the profile. */
  Initialise();

  const UISettings &ui_settings = CommonInterface::GetUISettings();

  PixelRect rc = GetClientRect();
  const PixelRect infobox_area_rc = GetInfoBoxAreaRect();

  const InfoBoxSettings &ib_settings = CommonInterface::GetUISettings().info_boxes;
  InfoBoxLayout::Layout ib_layout =
    InfoBoxLayout::Calculate(infobox_area_rc, GetActiveInfoBoxGeometry(),
                             ib_settings.scale_title_font,
                             rc.GetSize());
  ib_layout.outer_border = GetOuterBorder(infobox_area_rc, rc);

  assert(look != nullptr);
  look->InitialiseConfigured(CommonInterface::GetUISettings(),
                             Fonts::map, Fonts::map_bold,
                             ib_layout.control_size.width);

  InfoBoxManager::Create(*this, ib_layout, look->info_box);
  map_rect = infobox_area_rc.Contains(rc)
    ? ib_layout.remaining
    : rc;

  menu_bar = new MenuBar(*this, GetHudRect(), look->dialog.button);

  ReinitialiseLayout_vario(ib_layout);
  ReinitialiseLayoutTA(infobox_area_rc, ib_layout);
  ReinitialiseLayout_flarm(infobox_area_rc, ib_layout);

  ReinitialiseMapOverlayButtons();

#ifdef ANDROID
  /* create a rotate button (initially hidden) when orientation is
     DEFAULT (not forced) and the system auto-rotate setting is
     enabled; the button appears temporarily when the Java
     OrientationEventListener detects a physical orientation change */
  const PixelRect map_area_rect = GetMapAreaRect();
  if (ui_settings.display.orientation == DisplayOrientation::DEFAULT &&
      native_view != nullptr &&
      native_view->IsAutoRotateEnabled(Java::GetEnv())) {
    show_rotate_button = new ShowRotateButton();
    show_rotate_button->Create(*this, GetShowRotateButtonRect(map_area_rect));
    show_rotate_button->Hide();
  }
#endif

  map = new GlueMapWindow(*look);
  map->SetComputerSettings(CommonInterface::GetComputerSettings());
  map->SetMapSettings(CommonInterface::GetMapSettings());
  map->SetUIState(CommonInterface::GetUIState());
  map->Create(*this, map_rect);

  popup = new PopupMessage(*this, look->dialog, ui_settings);
  popup->Create(GetPopupRect());

  UpdateMapOverlayButtonLayout();
  if (menu_bar != nullptr)
    menu_bar->OnResize(GetHudRect());
}

void
MainWindow::InitialiseStorage() noexcept
{
  if (backend_components == nullptr ||
      backend_components->storage_manager == nullptr)
    return;

  /* Create a small adapter that forwards storage events to our
     private OnStorageEvent() method and register it directly
     with the StorageManager. */
  class Adapter final : public StorageEventListener {
    MainWindow &window_;
  public:
    explicit Adapter(MainWindow &w) noexcept : window_(w) {}
    void OnStorageEvent(const StorageEventInfo &info) noexcept override {
      window_.OnStorageEvent(info);
    }
  };

  storage_event_adapter_ = std::make_unique<Adapter>(*this);
  backend_components->storage_manager->AddEventListener(
    *storage_event_adapter_);

  /* this first layout may have been calculated before the system had
     applied the window flags we asked for at creation time */
  safe_area_timer.Schedule({});
}

void
MainWindow::DeinitialiseStorage() noexcept
{
  if (storage_event_adapter_ &&
      backend_components != nullptr &&
      backend_components->storage_manager != nullptr)
    backend_components->storage_manager->RemoveEventListener(
      *storage_event_adapter_);

  storage_event_adapter_.reset();
}

void
MainWindow::Deinitialise() noexcept
{
  InfoBoxManager::Destroy();

  delete menu_bar;
  menu_bar = nullptr;

  delete popup;
  popup = nullptr;

  // During destruction of GlueMapWindow WM_SETFOCUS gets called for
  // MainWindow which tries to set the focus to GlueMapWindow. Prevent
  // this issue by setting map to nullptr before calling delete.
  GlueMapWindow *temp_map = map;
  map = nullptr;
  delete temp_map;

  delete show_menu_button;
  show_menu_button = nullptr;
  delete show_recentre_button;
  show_recentre_button = nullptr;
  delete show_pilot_event_button;
  show_pilot_event_button = nullptr;
  delete show_zoom_out_button;
  show_zoom_out_button = nullptr;
  delete show_zoom_in_button;
  show_zoom_in_button = nullptr;

#ifdef ANDROID
  rotate_button_timer.Cancel();
  delete show_rotate_button;
  show_rotate_button = nullptr;
#endif

  vario.Clear();
  traffic_gauge.Clear();
  thermal_assistant.Clear();

  delete look;
  look = nullptr;
}

void
MainWindow::ReinitialiseLayout_vario(const InfoBoxLayout::Layout &layout) noexcept
{
  if (!layout.HasVario()) {
    vario.Clear();
    return;
  }

  FitVarioLook(*look, layout);

  if (!vario.IsDefined())
    vario.Set(new GlueGaugeVario(CommonInterface::GetLiveBlackboard(),
                                 look->vario));
  else
    static_cast<GlueGaugeVario *>(vario.Get())->ReinitialiseLook();

  vario.Move(layout.vario);
  vario.Show();

  // XXX vario->BringToTop();
}

void
MainWindow::ReinitialiseLayoutTA(PixelRect rc,
                                 const InfoBoxLayout::Layout &layout) noexcept
{
  /* the positions that do not avoid the InfoBoxes stay in the rect
     passed in, the InfoBox area, and may overlap them; the others get
     the free area that is left for the HUD elements */
  const PixelRect hud_rc = GetHudRect();

  unsigned sz = std::min(layout.control_size.height,
                         layout.control_size.width) * 2;
  unsigned mw = std::min((hud_rc.bottom - hud_rc.top),
                         (hud_rc.right - hud_rc.left));
  unsigned dia = std::min(sz, mw / 2);

  switch (CommonInterface::GetUISettings().thermal_assistant_position) {
  case (UISettings::ThermalAssistantPosition::BOTTOM_LEFT_AVOID_IB):
    /* above the map scale and its title, which it would hide */
    rc.bottom = hud_rc.bottom -
      int(GetMapScaleAndTitleClearance(look->map.overlay.small_font)) - Layout::Scale(8);
    rc.left = hud_rc.left;
    rc.right = rc.left + dia;
    break;
  case (UISettings::ThermalAssistantPosition::BOTTOM_RIGHT_AVOID_IB):
    rc.bottom = hud_rc.bottom;
    rc.right = hud_rc.right;
    rc.left = rc.right - dia;
    break;
  case (UISettings::ThermalAssistantPosition::BOTTOM_RIGHT):
    rc.left = rc.right - dia;
    break;
  case (UISettings::ThermalAssistantPosition::TOP_LEFT):
    rc.right = rc.left + dia;
    rc.bottom = rc.top + dia;
    break;
  case (UISettings::ThermalAssistantPosition::TOP_RIGHT):
    rc.left = rc.right - dia;
    rc.bottom = rc.top + dia;
    break;
  case (UISettings::ThermalAssistantPosition::CENTER_TOP):
    rc.left = (rc.left + rc.right - dia) / 2 - 1;
    rc.right = rc.left + dia;
    rc.bottom = rc.top + dia;
    break;
  case (UISettings::ThermalAssistantPosition::TOP_LEFT_AVOID_IB):
    rc.top = hud_rc.top;
    rc.left = hud_rc.left;
    rc.right = rc.left + dia;
    rc.bottom = rc.top + dia;
    break;
  case (UISettings::ThermalAssistantPosition::TOP_RIGHT_AVOID_IB):
    rc.top = hud_rc.top;
    rc.right = hud_rc.right;
    rc.left = rc.right - dia;
    rc.bottom = rc.top + dia;
    break;
  case (UISettings::ThermalAssistantPosition::CENTER_TOP_AVOID_IB):
    rc.top = hud_rc.top;
    rc.left = (hud_rc.left + hud_rc.right - dia) / 2 - 1;
    rc.right = rc.left + dia;
    rc.bottom = rc.top + dia;
    break; 
  default: // BOTTOM_LEFT
    rc.right = rc.left + dia;
    break;
  }
  rc.top = rc.bottom - dia;
  thermal_assistant.Move(rc);
}

void
MainWindow::ReinitialiseLayout() noexcept
{
  if (map == nullptr)
    /* without the MapWindow, it is safe to assume that the MainWindow
       is just being initialized, and the InfoBoxes aren't initialized
       yet either, so there is nothing to do here */
    return;

  const PixelRect rc = GetClientRect();
  const PixelRect infobox_area_rc = GetInfoBoxAreaRect();

#ifndef ENABLE_OPENGL
  if (draw_thread == nullptr)
    /* no layout changes during startup */
    return;
#endif

  InfoBoxManager::Destroy();

  const UISettings &ui_settings = CommonInterface::GetUISettings();

  InfoBoxLayout::Layout ib_layout =
    InfoBoxLayout::Calculate(infobox_area_rc, GetActiveInfoBoxGeometry(),
                             ui_settings.info_boxes.scale_title_font,
                             rc.GetSize());

  ib_layout.outer_border = GetOuterBorder(infobox_area_rc, rc);

  look->ReinitialiseLayout(ib_layout.control_size.width, ui_settings.info_boxes.scale_title_font);

  InfoBoxManager::Create(*this, ib_layout, look->info_box);
  InfoBoxManager::ProcessTimer();

  /* wherever the InfoBoxes and gauges were kept clear of the system
     bars and the display cutout, the map takes the whole client area
     and slides underneath them.  It cannot do less: to reach the
     screen border past an InfoBox row it has to span that row, and
     one rectangle cannot leave the InfoBoxes out and still cover the
     strip beyond them.

     @see GlueMapWindow::UpdateProjection(), which keeps the aircraft
     in the part of the map that is not hidden behind the InfoBoxes */
  map_rect = infobox_area_rc.Contains(rc)
    ? ib_layout.remaining
    : rc;

  /* the areas must avoid the InfoBoxes, which the map itself may
     now be hiding behind */
  area_stack_rect = ib_layout.remaining.Intersection(infobox_area_rc);

  ReinitialiseLayout_vario(ib_layout);

  if (map != nullptr) {
    if (FullScreen)
      InfoBoxManager::Hide();
    else
      InfoBoxManager::Show();

    LayoutMapArea();
    map->FullRedraw();
  }

  LayoutHudElements();

  UpdateMapOverlayButtonLayout();

  if (menu_bar != nullptr)
    menu_bar->OnResize(GetHudRect());

  if (map != nullptr)
    map->BringToBottom();

  RaiseBottomBannerWidget();
}

void
MainWindow::CheckInfoBoxGeometry() noexcept
{
  if (map == nullptr || !InfoBoxManager::IsReady())
    /* still starting up; InitialiseConfigured() picks the right
       geometry anyway */
    return;

  /* InfoBoxLayout::Layout::geometry is the validated geometry, so
     validate the new one as well before comparing */
  if (InfoBoxLayout::Calculate(GetClientRect(),
                               GetActiveInfoBoxGeometry()).geometry ==
      InfoBoxManager::layout.geometry)
    return;

  ReinitialiseLayout();
}

void
MainWindow::ReinitialiseLayout_flarm(PixelRect rc,
                                     const InfoBoxLayout::Layout &ib_layout) noexcept
{
  TrafficSettings::GaugeLocation val =
    CommonInterface::GetUISettings().traffic.gauge_location;

  // Automatic mode - follow info boxes
  if (val == TrafficSettings::GaugeLocation::AUTO) {
    switch (InfoBoxManager::layout.geometry) {
    case InfoBoxSettings::Geometry::TOP_LEFT_8:
    case InfoBoxSettings::Geometry::TOP_LEFT_12:
      if (InfoBoxManager::layout.landscape)
        val = TrafficSettings::GaugeLocation::BOTTOM_LEFT;
      else
        val = TrafficSettings::GaugeLocation::TOP_RIGHT;
      break;

    default:
      val = TrafficSettings::GaugeLocation::BOTTOM_RIGHT;    // Assume bottom right unles...
      break;
    }
  }

  const PixelRect hud_rc = GetHudRect();

  unsigned sz = std::min(ib_layout.control_size.height,
                         ib_layout.control_size.width) * 2;
  unsigned mw = std::min((hud_rc.bottom - hud_rc.top),
                         (hud_rc.right - hud_rc.left));
  unsigned dia = std::min(sz, mw / 2);

  switch (val) {
  case TrafficSettings::GaugeLocation::TOP_LEFT:
    rc.right = rc.left + dia;
    rc.bottom = rc.top + dia;
    break;

  case TrafficSettings::GaugeLocation::TOP_RIGHT:
    rc.left = rc.right - dia;
    rc.bottom = rc.top + dia;
    break;

  case TrafficSettings::GaugeLocation::BOTTOM_LEFT:
    rc.right = rc.left + dia;
    rc.top = rc.bottom - dia;
    break;

  case TrafficSettings::GaugeLocation::CENTER_TOP:
    rc.left = (rc.left + rc.right - dia) / 2 - 1;
    rc.right = rc.left + dia;
    rc.bottom = rc.top + dia;
    break;

  case TrafficSettings::GaugeLocation::CENTER_BOTTOM:
    rc.left = (rc.left + rc.right - dia) / 2 - 1;
    rc.right = rc.left + dia;
    rc.top = rc.bottom - dia;
    break;

  case TrafficSettings::GaugeLocation::TOP_LEFT_AVOID_IB:
    rc.top = hud_rc.top;
    rc.left = hud_rc.left;
    rc.right = rc.left + dia;
    rc.bottom = rc.top + dia;
    break;

  case TrafficSettings::GaugeLocation::TOP_RIGHT_AVOID_IB:
    rc.top = hud_rc.top;
    rc.right = hud_rc.right;
    rc.left = rc.right - dia;
    rc.bottom = rc.top + dia;
    break;

  case TrafficSettings::GaugeLocation::BOTTOM_LEFT_AVOID_IB:
    rc.bottom = hud_rc.bottom;
    rc.left = hud_rc.left;
    rc.right = rc.left + dia;
    rc.top = rc.bottom - dia;
    break;

  case TrafficSettings::GaugeLocation::CENTER_TOP_AVOID_IB:
    rc.top = hud_rc.top;
    rc.left = (hud_rc.left + hud_rc.right - dia) / 2 - 1;
    rc.right = rc.left + dia;
    rc.bottom = rc.top + dia;
    break;

  case TrafficSettings::GaugeLocation::CENTER_BOTTOM_AVOID_IB:
    rc.bottom = hud_rc.bottom;
    rc.left = (hud_rc.left + hud_rc.right - dia) / 2 - 1;
    rc.right = rc.left + dia;
    rc.top = rc.bottom - dia;
    break;

  case TrafficSettings::GaugeLocation::BOTTOM_RIGHT_AVOID_IB:
    rc.bottom = hud_rc.bottom;
    rc.right = hud_rc.right;
    rc.left = rc.right - dia;
    rc.top = rc.bottom - dia;
    break;

  default:    // aka flBottomRight
    rc.left = rc.right - dia;
    rc.top = rc.bottom - dia;
    break;
  }

  /* above the "Menu" button, which it would hide in the bottom right
     corner */
  if (CommonInterface::GetUISettings().show_menu_button) {
    /* and above the zoom buttons */
    PixelRect menu_rc = GetShowMenuButtonRect(hud_rc);
    menu_rc.top = GetShowZoomButtonRect(hud_rc,
                                        ShowZoomButton::Sign::ZOOM_IN).top;
    if (rc.OverlapsWith(menu_rc)) {
      const int bottom = menu_rc.top - int(Layout::GetTextPadding());
      rc.top -= rc.bottom - bottom;
      rc.bottom = bottom;
    }
  }

  ++rc.top;
  ++rc.left;
  traffic_gauge.Move(rc);
}

void
MainWindow::ReinitialiseLook() noexcept
{
  const InfoBoxSettings &ib_settings = CommonInterface::GetUISettings().info_boxes;
  const InfoBoxLayout::Layout ib_layout =
    InfoBoxLayout::Calculate(GetClientRect(), GetActiveInfoBoxGeometry(),
                             ib_settings.scale_title_font);

  assert(look != nullptr);
  look->InitialiseConfigured(CommonInterface::GetUISettings(),
                             Fonts::map, Fonts::map_bold,
                             ib_layout.control_size.width);

  /* InitialiseConfigured fits the dial to an InfoBox. Size it to the
     gauge that is actually on screen. */
  const PixelRect rc = GetClientRect();
  const InfoBoxLayout::Layout placed =
    InfoBoxLayout::Calculate(GetInfoBoxAreaRect(), GetActiveInfoBoxGeometry(),
                             ib_settings.scale_title_font, rc.GetSize());
  if (placed.HasVario()) {
    FitVarioLook(*look, placed);
    if (vario.IsDefined())
      static_cast<GlueGaugeVario *>(vario.Get())->ReinitialiseLook();
  }

  InfoBoxManager::ScheduleRedraw();
}

#ifdef ANDROID

void
MainWindow::OnLook() noexcept
{
  ReinitialiseLook();
}

#endif // ANDROID

void
MainWindow::OnTaskReceived() noexcept
{
  if (!IsRunning())
    /* postpone until XCSoar is running */
    return;

  if (HasVisibleTaskManager()) {
    /* the task manager may be the dialog that started the scan in the
       first place; give the task straight to it rather than stacking a
       second one on top */
    if (auto task = GetReceivedTask())
      TaskManagerReceiveTask(std::move(task));
    return;
  }

  if (HasDialog())
    /* don't intercept an existing modal dialog; the task stays
       pending and RunTimer() offers it again later */
    return;

  auto task = GetReceivedTask();
  if (!task)
    return;

  dlgTaskManagerShowModal(std::move(task));
}

/**
 * Trampoline for PostReceivedTask(): the event loop calls this on the
 * UI thread, where opening a dialog is safe.
 */
static void
ShowReceivedTask(void *ctx) noexcept
{
  ((MainWindow *)ctx)->OnTaskReceived();
}

void
PostReceivedTask() noexcept
{
  if (UI::event_queue != nullptr && CommonInterface::main_window != nullptr)
    UI::event_queue->InjectCall(ShowReceivedTask,
                                CommonInterface::main_window);
}

void
MainWindow::Destroy() noexcept
{
  Deinitialise();

  TopWindow::Destroy();
}

void
MainWindow::FinishStartup() noexcept
{
  timer.Schedule(std::chrono::milliseconds(500)); // 2 times per second

  ResumeThreads();
}

void
MainWindow::BeginShutdown() noexcept
{
  timer.Cancel();

  refresh_info_boxes_pending = false;
  page_actions_update_pending = false;
  refresh_info_boxes_notify.ClearNotification();
  page_actions_update_notify.ClearNotification();

  /* the widgets in these slots may belong to the monitors (airspace
     warning, task advance), which Shutdown() deletes right after this;
     a widget left alive until OnDestroy() would unregister itself from
     a monitor that no longer exists */
  KillBottomBannerWidget();
  KillTopWidget();
  KillBottomWidget();
}

void
MainWindow::SuspendThreads() noexcept
{
  if (map != nullptr)
    map->SuspendThreads();
}

void
MainWindow::ResumeThreads() noexcept
{
  if (map != nullptr)
    map->ResumeThreads();
}

void
MainWindow::SetDefaultFocus() noexcept
{
  if (map != nullptr && widget == nullptr)
    map->SetFocus();
  else if (widget == nullptr || !widget->SetFocus())
    SetFocus();
}

void
MainWindow::FlushRendererCaches() noexcept
{
  if (map != nullptr)
    map->FlushCaches();
}

void
MainWindow::FullRedraw() noexcept
{
  if (map != nullptr)
    map->FullRedraw();
}

void
MainWindow::OnStorageNotify() noexcept
{
  if (backend_components == nullptr ||
      backend_components->storage_manager == nullptr)
    return;

  backend_components->storage_manager->ProcessPendingChanges();
}

void
MainWindow::OnStorageEvent(const StorageEventInfo &info) noexcept
{
  /* Show a popup only when the map is active and no dialog is
     currently open.  This avoids queueing stale storage popups while
     a modal dialog is shown and replaying them afterwards. */
  if (GetMapIfActive() == nullptr || HasDialog())
    return;

  if (!popup)
    return;

  const std::string msg = info.Format();
  if (!msg.empty())
    popup->AddMessage(msg.c_str());
}

// Windows event handlers

#ifdef USE_WINUSER
LRESULT
MainWindow::OnMessage(HWND hWnd, UINT message,
                      WPARAM wParam, LPARAM lParam) noexcept
{
  switch (message) {
  case WM_DEVICECHANGE:
    /* Forward device change notifications to the storage hotplug
       forwarder which will call the registered
       WindowsStorageHotplugMonitor. */
    Storage::Win::ForwardDeviceChange(wParam, lParam);
    break;
  }

  return SingleWindow::OnMessage(hWnd, message, wParam, lParam);
}
#endif

void
MainWindow::OnResize(PixelSize new_size) noexcept
{
  const auto old_font_scale = Layout::font_scale;
  Layout::Initialise(GetDisplay(), new_size,
                     CommonInterface::GetUISettings().GetPercentScale(),
                     CommonInterface::GetUISettings().custom_dpi,
                     CommonInterface::GetUISettings().viewing_distance);

  /* fonts and symbols grow and shrink with the window; an open dialog
     needs the new fonts before it calculates its layout */
  const bool new_fonts = Layout::font_scale != old_font_scale &&
    look != nullptr && map != nullptr;
  if (new_fonts)
    Initialise();

  SingleWindow::OnResize(new_size);

  if (new_fonts)
    ReinitialiseLook();

  ReinitialiseLayout();

  /* the overlay menu sits on the map, clear of the InfoBoxes */
  if (menu_bar != nullptr)
    menu_bar->OnResize(GetHudRect());

  /* the banner's height may have changed with the new width */
  ReinitialiseDialogs();

  ProgressGlue::Move(GetSafeAreaRect());
}

void
MainWindow::OnSetFocus() noexcept
{
  SingleWindow::OnSetFocus();

  if (!HasDialog()) {
    /* the main window should never have the keyboard focus; if we
       happen to get the focus despite of that, forward it to the map
       window to make keyboard shortcuts work */
    if (map != nullptr && widget == nullptr)
      map->SetFocus();
    else if (widget != nullptr)
      widget->SetFocus();
  } else
    /* recover the dialog focus if it got lost */
    GetTopDialog().FocusFirstControl();
}

void
MainWindow::StopDragging() noexcept
{
  if (!dragging)
    return;

  dragging = false;
  ReleaseCapture();
}

void
MainWindow::OnCancelMode() noexcept
{
  SingleWindow::OnCancelMode();
  StopDragging();
}

bool
MainWindow::OnMouseDown(PixelPoint p) noexcept
{
  if (SingleWindow::OnMouseDown(p))
    return true;

  if (!dragging && !HasDialog()) {
    dragging = true;
    SetCapture();
    gestures.Start(p, Layout::Scale(20));
  }

  return true;
}

bool
MainWindow::OnMouseUp(PixelPoint p) noexcept
{
  if (SingleWindow::OnMouseUp(p))
    return true;

  if (dragging) {
    StopDragging();

    const char *gesture = gestures.Finish();
    if (gesture && InputEvents::processGesture(gesture))
      return true;
  }

  return false;
}

bool
MainWindow::OnMouseDouble(PixelPoint p) noexcept
{
  if (SingleWindow::OnMouseDouble(p))
    return true;

  StopDragging();

  if (!HasDialog())
    InputEvents::ShowMenu();
  return false;
}

bool
MainWindow::OnMouseMove(PixelPoint p, unsigned keys) noexcept
{
  if (SingleWindow::OnMouseMove(p, keys))
    return true;

  if (dragging)
    gestures.Update(p);

  return true;
}

bool
MainWindow::OnKeyDown(unsigned key_code) noexcept
{
  return (HaveBottomBannerWidget() &&
          bottom_banner_widget->GetWindow().IsVisible() &&
          bottom_banner_widget->KeyPress(key_code)) ||
    (widget != nullptr && widget->KeyPress(key_code)) ||
    (HaveTopWidget() && top_widget->KeyPress(key_code)) ||
    (HaveBottomWidget() && bottom_widget->KeyPress(key_code)) ||
    InputEvents::processKey(key_code) ||
    SingleWindow::OnKeyDown(key_code);
}

inline void
MainWindow::LateInitialise() noexcept
{
  if (late_initialised)
    return;

  late_initialised = true;

  if (backend_components->devices != nullptr) {
    /* this OperationEnvironment instance must be persistent, because
       DeviceDescriptor::Open() is asynchronous */
    static PopupOperationEnvironment env;

    /* opening all devices needs to be postponed to here because
       during early initialisation (before the main event loop runs),
       opening some devices may be intercepted by Android which pauses
       XCSoar in order to ask the user for permission; pausing works
       properly only if the main event loop runs */
    backend_components->devices->Open(env);
  }
}

void
MainWindow::RunTimer() noexcept
{
  LateInitialise();

  CheckSafeAreaChange();

  /* if we still havn't processed the task that was received from a QR
     code, ask the event loop for OnTaskReceived() again; we must not
     open the task manager dialog here because it would block the timer
     while the dialog is open */
  if (IsRunning() && !HasDialog() && HasReceivedTask())
    PostReceivedTask();

  ProcessTimer();

#ifdef ENABLE_OPENGL
  if (GlueMapWindow *m = GetMapIfActive())
    m->PollTerrainQuantisationIdle();
#endif

  UpdateGaugeVisibility();
  UpdatePilotEventButton();

  if (CommonInterface::GetUISettings().thermal_assistant_position == UISettings::ThermalAssistantPosition::OFF) {
    thermal_assistant.Clear();
  } else if (!CommonInterface::Calculated().circling ||
             InputEvents::IsFlavour("TA")) {
    thermal_assistant.Hide();
  } else if (!HasDialog()) {
    if (!thermal_assistant.IsDefined())
      thermal_assistant.Set(new GaugeThermalAssistant(CommonInterface::GetLiveBlackboard(),
                                                      look->thermal_assistant_gauge));

    if (!thermal_assistant.IsVisible()) {
      thermal_assistant.Show();

      GaugeThermalAssistant *widget =
        (GaugeThermalAssistant *)thermal_assistant.Get();
      widget->Raise();
    }
  }

  battery_timer.Process();
}

void
MainWindow::SendGPSUpdate(const bool vario_bar_redraw) noexcept
{
  vario_bar_redraw_pending = vario_bar_redraw;
  gps_notify.SendNotification();
}

void
MainWindow::OnGpsNotify() noexcept
{
  PopupOperationEnvironment env;
  UIReceiveSensorData(env);

  if (std::exchange(vario_bar_redraw_pending, false) &&
      CommonInterface::GetMapSettings().vario_bar_enabled) {
    if (GlueMapWindow *m = GetMapIfActive())
      m->InjectRedraw();
  }
}

void
MainWindow::OnCalculatedNotify() noexcept
{
  UIReceiveCalculatedData();
}

void
MainWindow::OnRefreshInfoBoxesNotify() noexcept
{
  refresh_info_boxes_pending = false;

  if (!InfoBoxManager::IsReady())
    return;

  InfoBoxManager::SetDirty();
  InfoBoxManager::ProcessTimer();
  SetUIState(CommonInterface::GetUIState());
}

void
MainWindow::ScheduleRefreshInfoBoxes() noexcept
{
  if (refresh_info_boxes_pending)
    return;

  refresh_info_boxes_pending = true;
  refresh_info_boxes_notify.SendNotification();
}

void
MainWindow::OnPageActionsUpdateNotify() noexcept
{
  page_actions_update_pending = false;
  PageActions::Update();
}

void
MainWindow::SchedulePageActionsUpdate() noexcept
{
  if (page_actions_update_pending)
    return;

  page_actions_update_pending = true;
  page_actions_update_notify.SendNotification();
}

void
MainWindow::OnRestorePageNotify() noexcept
{
  if (restore_page_pending)
    PageActions::Restore();
}

#ifdef ANDROID
void
MainWindow::OnRotationSuggestion() noexcept
{
  if (show_rotate_button == nullptr)
    return;

  show_rotate_button->Show();
  rotate_button_timer.Schedule(std::chrono::seconds{5});
}

void
MainWindow::OnRotateButtonTimeout() noexcept
{
  if (show_rotate_button != nullptr)
    show_rotate_button->Hide();
}
#endif

void
MainWindow::OnDestroy() noexcept
{
  timer.Cancel();

  KillBottomBannerWidget();
  KillWidget();
  KillTopWidget();
  KillBottomWidget();

  SingleWindow::OnDestroy();
}

bool
MainWindow::OnClose() noexcept
{
  if (HasDialog() || !IsRunning())
    /* no shutdown dialog if XCSoar hasn't completed initialization
       yet (e.g. if we are in the simulator prompt) */
    return SingleWindow::OnClose();

  if (UIActions::CheckShutdown()) {
    PostQuit();
  }
  return true;
}

void
MainWindow::OnPaint(Canvas &canvas) noexcept
{
  if (HaveTopWidget() && map != nullptr) {
    /* draw a separator between top widget and map */
    PixelRect rc = map->GetPosition();
    rc.bottom = rc.top;
    rc.top -= separator_height;
    canvas.DrawFilledRectangle(rc, COLOR_BLACK);
  }

  const bool map_banner = HaveBottomBannerWidget() && !HasDialog();
  if ((map_banner || HaveBottomWidget()) && map != nullptr) {
    /* draw a separator between the map and the strip below it */
    PixelRect rc = map->GetPosition();
    rc.top = rc.bottom;
    rc.bottom += separator_height;
    canvas.DrawFilledRectangle(rc, COLOR_BLACK);
  }

  if (map_banner && HaveBottomWidget()) {
    /* separator between the warning banner and the configured bottom
       area; the map may extend underneath both */
    const PixelRect area_stack_rc = GetAreaStackRect();
    PixelRect above_bottom = area_stack_rc;
    if (HaveTopWidget())
      above_bottom = GetMapRectBelow(above_bottom,
                                     GetTopWidgetRect(area_stack_rc,
                                                      top_widget));

    const PixelRect bottom_rect =
      GetBottomWidgetRect(area_stack_rc, bottom_widget);
    above_bottom = GetMapRectAbove(above_bottom, bottom_rect);
    const PixelRect banner_rect =
      GetBottomWidgetRect(above_bottom, bottom_banner_widget);

    PixelRect rc = banner_rect;
    rc.top = banner_rect.bottom;
    rc.bottom = bottom_rect.top;
    if (rc.top < rc.bottom)
      canvas.DrawFilledRectangle(rc, COLOR_BLACK);
  }

  SingleWindow::OnPaint(canvas);

  if (HasMaximisedDialog() && !HasFullScreenDialog()) {
    /* the dialog covers the safe area only; painting the map and the
       InfoBoxes around it would be restless.  A fullscreen dialog
       (Fly/Simulator) paints its own gradient into the unsafe
       edges. */
    const PixelRect rc = GetClientRect(), safe_rc = GetSafeAreaRect();

    if (safe_rc.top > rc.top)
      canvas.DrawFilledRectangle({rc.left, rc.top, rc.right, safe_rc.top},
                                 COLOR_BLACK);
    if (safe_rc.bottom < rc.bottom)
      canvas.DrawFilledRectangle({rc.left, safe_rc.bottom,
                                  rc.right, rc.bottom}, COLOR_BLACK);
    if (safe_rc.left > rc.left)
      canvas.DrawFilledRectangle({rc.left, safe_rc.top,
                                  safe_rc.left, safe_rc.bottom}, COLOR_BLACK);
    if (safe_rc.right < rc.right)
      canvas.DrawFilledRectangle({safe_rc.right, safe_rc.top,
                                  rc.right, safe_rc.bottom}, COLOR_BLACK);
  }
}

void
MainWindow::SetFullScreen(bool _full_screen) noexcept
{
  if (_full_screen == FullScreen)
    return;

  FullScreen = _full_screen;

  if (FullScreen)
    InfoBoxManager::Hide();
  else
    InfoBoxManager::Show();

  if (map != nullptr) {
    LayoutMapArea();

    /* the map itself may keep its position and only the margins
       change, which neither moves the window nor re-renders it */
    map->FullRedraw();

    UpdateMapOverlayButtonLayout();
  }

  LayoutHudElements();
  RaiseBottomBannerWidget();

  UpdateVarioGaugeVisibility();
}

#ifdef HAVE_FULL_SCREEN_SETTING

void
MainWindow::ApplyFullScreenSettings() noexcept
{
  [[maybe_unused]] const DisplaySettings &settings =
    CommonInterface::GetUISettings().display;

#ifdef ANDROID
  /* the Android surface shrinks or grows when the system bars appear
     or disappear; the resulting resize event updates the layout */
  native_view->SetFullScreen(Java::GetEnv(), settings.full_screen);
#elif defined(__APPLE__) && TARGET_OS_IPHONE
  const bool status_bar_hidden = !settings.IsStatusBarVisible();

  if (settings.full_screen == GetFullScreenMode() &&
      status_bar_hidden == GetStatusBarHidden())
    return;

  UI::TopWindow::SetFullScreenMode(settings.full_screen);
  UI::TopWindow::SetStatusBarHidden(status_bar_hidden);

  /* on iOS, the window covers the whole screen either way and no
     resize event is generated; only the usable area (the safe area)
     changes, so update the layout explicitly */
  OnResize(GetSize());

  /* iOS updates the safe area only after this run loop iteration, so
     the layout above was calculated for the old one; re-check as soon
     as possible instead of waiting for the periodic timer, which
     would leave the InfoBoxes in the wrong place for up to half a
     second after startup */
  safe_area_timer.Schedule({});
#endif
}

#endif /* HAVE_FULL_SCREEN_SETTING */

void
MainWindow::SetTerrain(RasterTerrain *terrain) noexcept
{
  if (map != nullptr)
    map->SetTerrain(terrain);
}

void
MainWindow::SetTopography(TopographyStore *topography) noexcept
{
  if (map != nullptr)
    map->SetTopography(topography);
}

void
MainWindow::SetComputerSettings(const ComputerSettings &settings_computer) noexcept
{
  if (map != nullptr)
    map->SetComputerSettings(settings_computer);
}

void
MainWindow::SetMapSettings(const MapSettings &settings_map) noexcept
{
  if (map != nullptr)
    map->SetMapSettings(settings_map);
}

void
MainWindow::SetUIState(const UIState &ui_state) noexcept
{
  if (map != nullptr) {
    map->SetUIState(ui_state);
    map->FullRedraw();
  }
}

GlueMapWindow *
MainWindow::GetMapIfActive() noexcept
{
  return IsMapActive() ? map : nullptr;
}

GlueMapWindow *
MainWindow::ActivateMap() noexcept
{
  restore_page_pending = false;

  if (map == nullptr)
    return nullptr;

  if (widget != nullptr) {
    KillWidget();

    LayoutMapArea();
    map->Show();
    RaiseBottomBannerWidget();
    map->SetFocus();
    UpdateMapOverlayButtonLayout();

#ifndef ENABLE_OPENGL
    if (draw_suspended) {
      draw_suspended = false;
      draw_thread->Resume();
    }
#endif
  }

  return map;
}

void
MainWindow::DeferredRestorePage() noexcept
{
  if (restore_page_pending)
    return;

  restore_page_pending = true;
  restore_page_notify.SendNotification();
}

void
MainWindow::KillWidget() noexcept
{
  if (widget == nullptr)
    return;

  /* Clear the pointer before destroying.  On Windows, DestroyWindow on
     a focused child (e.g. FLARM radar) can re-enter OnSetFocus(); if
     #widget still pointed here, WindowWidget::SetFocus() would assert
     after the native window was already destroyed (#2824). */
  Widget *const old = widget;
  widget = nullptr;
  InputEvents::SetFlavour(nullptr);

  old->Leave();
  old->Hide();
  old->Unprepare();
  delete old;
}

void
MainWindow::KillTopWidget() noexcept
{
  if (top_widget == nullptr)
    return;

  Widget *const old = top_widget;
  top_widget = nullptr;

  old->Hide();
  old->Unprepare();
  delete old;
}

void
MainWindow::SetTopWidget(Widget *_widget) noexcept
{
  if (top_widget == nullptr && _widget == nullptr)
    return;

  KillTopWidget();

  top_widget = _widget;

  PixelRect main_rect = GetMainRect();
  const PixelRect top_rect = GetTopWidgetRect(main_rect,
                                              top_widget);
  if (top_widget != nullptr) {
    top_widget->Initialise(*this, top_rect);
    top_widget->Prepare(*this, top_rect);
    top_widget->Show(top_rect);
  }

  LayoutMapArea();
  map->FullRedraw();

  UpdateMapOverlayButtonLayout();
}

void
MainWindow::KillBottomWidget() noexcept
{
  if (bottom_widget == nullptr)
    return;

  Widget *const old = bottom_widget;
  bottom_widget = nullptr;

  old->Hide();

  old->Unprepare();
  delete old;
}

void
MainWindow::KillBottomBannerWidget() noexcept
{
  if (bottom_banner_widget == nullptr)
    return;

  WindowWidget *const old = bottom_banner_widget;
  bottom_banner_widget = nullptr;
  SetDialogOverlay(nullptr);

  if (old->GetWindow().IsVisible())
    old->Hide();

  old->Unprepare();
  delete old;
}

void
MainWindow::RaiseBottomBannerWidget() noexcept
{
  if (HaveBottomBannerWidget() &&
      bottom_banner_widget->GetWindow().IsVisible()) {
    BringToTopBelowDialogs(bottom_banner_widget->GetWindow());
    if (menu_bar != nullptr && !HasDialog())
      menu_bar->BringToTop(*this);
  }
}

void
MainWindow::SetBottomWidget(Widget *_widget) noexcept
{
  if (bottom_widget == nullptr && _widget == nullptr)
    return;

  if (map == nullptr) {
    /* this doesn't work without a map */
    delete _widget;
    return;
  }

  KillBottomWidget();

  bottom_widget = _widget;

  PixelRect main_rect = GetMainRect();
  const PixelRect top_rect = GetTopWidgetRect(main_rect,
                                              top_widget);
  main_rect = GetMapRectBelow(main_rect, top_rect);
  if (HaveTopWidget())
    top_widget->Move(top_rect);

  if (bottom_widget != nullptr) {
    /*
     * Prepare the bottom widget with the full available main area
     * first, so it can create child controls and report its final
     * minimum size before GetBottomWidgetRect() computes the actual
     * bottom rectangle.
     */
    bottom_widget->Initialise(*this, main_rect);
    bottom_widget->Prepare(*this, main_rect);
  }

  const PixelRect bottom_rect = GetBottomWidgetRect(main_rect,
                                                    bottom_widget);

  if (bottom_widget != nullptr)
    bottom_widget->Show(bottom_rect);

  LayoutMapArea();
  map->FullRedraw();

  UpdateMapOverlayButtonLayout();
}

void
MainWindow::SetBottomBannerWidget(WindowWidget *_widget) noexcept
{
  if (bottom_banner_widget == nullptr && _widget == nullptr)
    return;

  if (map == nullptr) {
    /* this doesn't work without a map */
    delete _widget;
    return;
  }

  if (_widget == nullptr)
    /* the second tap of a double tap on the alert must not open
       something on the map */
    map->BlockTaps();

  KillBottomBannerWidget();

  bottom_banner_widget = _widget;

  if (bottom_banner_widget != nullptr) {
    PixelRect available = GetMainRect();
    available = GetMapRectBelow(available,
                                GetTopWidgetRect(available, top_widget));
    available = GetMapRectAbove(available,
                                GetBottomWidgetRect(available, bottom_widget));

    /* Prepare with the available active-content area so the banner can
       determine its final minimum size. */
    bottom_banner_widget->Initialise(*this, available);
    bottom_banner_widget->Prepare(*this, available);
  }

  if (HaveBottomBannerWidget()) {
    bottom_banner_widget->Show(GetBottomBannerRect());
    if (bottom_banner_hidden)
      bottom_banner_widget->GetWindow().Hide();
    RaiseBottomBannerWidget();
  }

  LayoutMapArea();
  map->FullRedraw();

  UpdateMapOverlayButtonLayout();
}

void
MainWindow::SetBottomBannerVisible(bool visible) noexcept
{
  /* also for the widget that may replace the current one */
  bottom_banner_hidden = !visible;

  if (bottom_banner_widget == nullptr || map == nullptr)
    return;

  bottom_banner_widget->GetWindow().SetVisible(visible);
  LayoutMapArea();
  map->FullRedraw();
  UpdateMapOverlayButtonLayout();
}

void
MainWindow::SetWidget(Widget *_widget) noexcept
{
  assert(_widget != nullptr);

  restore_page_pending = false;

  /* delete the old widget */
  KillWidget();

  /* hide the map (might be hidden already) */
  if (map != nullptr) {
    map->FastHide();

#ifndef ENABLE_OPENGL
    if (!draw_suspended) {
      draw_suspended = true;
      draw_thread->BeginSuspend();
    }
#endif
  }

  widget = _widget;

  const PixelRect area = GetAreaStackRect();
  widget->Initialise(*this, area);
  widget->Prepare(*this, area);
  LayoutMapArea();
  widget->Show(GetHudRect());
  RaiseBottomBannerWidget();

  UpdateMapOverlayButtonLayout();

  if (!widget->SetFocus())
    SetFocus();
}

Widget *
MainWindow::GetFlavourWidget(const char *flavour) noexcept
{
  return InputEvents::IsFlavour(flavour)
    ? widget
    : nullptr;
}

void
MainWindow::ShowMenu(const Menu &menu, const Menu *overlay, bool full) noexcept
{
  assert(menu_bar != nullptr);

  /* place the buttons now, not only at resize: the map area may
     have changed since the MenuBar was created */
  menu_bar->OnResize(GetHudRect());
  MenuGlue::Set(*menu_bar, menu, overlay, full);
  /* Menus overlay the page; opening them must not move its bottom area. */
  RaiseBottomBannerWidget();
}

bool
MainWindow::IsMenuButtonEnabled(unsigned idx) noexcept
{
  assert(menu_bar != nullptr);

  return menu_bar->IsButtonEnabled(idx);
}

void
MainWindow::UpdateVarioGaugeVisibility() noexcept
{
  bool full_screen = GetFullScreen();

  vario.SetVisible(!full_screen &&
                   !CommonInterface::GetUIState().screen_blanked);
}

void
MainWindow::UpdateGaugeVisibility() noexcept
{
  UpdateVarioGaugeVisibility();
  UpdateTrafficGaugeVisibility();
}

void
MainWindow::UpdateTrafficGaugeVisibility() noexcept
{
  const FlarmData &flarm = CommonInterface::Basic().flarm;

  bool traffic_visible =
    (force_traffic_gauge ||
     (CommonInterface::GetUISettings().traffic.enable_gauge &&
      !flarm.traffic.IsEmpty())) &&
    !CommonInterface::GetUIState().screen_blanked &&
    /* hide the traffic gauge while the traffic widget is visible, to
       avoid showing the same information twice */
    !InputEvents::IsFlavour("Traffic");

  if (traffic_visible && suppress_traffic_gauge) {
    if (flarm.status.available &&
        flarm.status.alarm_level != FlarmTraffic::AlarmType::NONE)
      suppress_traffic_gauge = false;
    else
      traffic_visible = false;
  }

  if (traffic_visible) {
    if (HasDialog())
      return;

    if (!flarm.traffic.InCloseRange()) {
      traffic_gauge.Hide();
      return;
    }

    if (!traffic_gauge.IsDefined())
      traffic_gauge.Set(new GaugeFLARM(CommonInterface::GetLiveBlackboard(),
                                       GetLook().flarm_gauge));

    if (!traffic_gauge.IsVisible()) {
      traffic_gauge.Show();

      GaugeFLARM *widget = (GaugeFLARM *)traffic_gauge.Get();
      widget->Raise();
    }
  } else
    traffic_gauge.Hide();
}

const MapWindowProjection &
MainWindow::GetProjection() const noexcept
{
  AssertThread();
  assert(map != nullptr);

  return map->VisibleProjection();
}

void
MainWindow::ToggleSuppressFLARMRadar() noexcept
{
  suppress_traffic_gauge = !suppress_traffic_gauge;
}

void
MainWindow::ToggleForceFLARMRadar() noexcept
{
  force_traffic_gauge = !force_traffic_gauge;
  CommonInterface::SetUISettings().traffic.enable_gauge = force_traffic_gauge;
}
