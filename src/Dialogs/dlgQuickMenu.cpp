// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Asset.hpp"
#include "Dialogs/Dialogs.h"
#include "Dialogs/LitePages.hpp"
#include "Form/Button.hpp"
#include "Form/Form.hpp"
#include "Input/InputEvents.hpp"
#include "Language/Language.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Screen/Layout.hpp"
#include "UIGlobals.hpp"
#include "ui/event/KeyCode.hpp"
#include "ui/window/PaintWindow.hpp"

#include <boost/container/static_vector.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>

/**
 * Tapping the darkened map around the tiles closes the menu.
 */
class LiteMenuBackdrop final : public PaintWindow {
  WndForm &dialog;

  /** the upper edge of the sheet below the tiles */
  int sheet_top = 0;

public:
  void SetSheetTop(int top) noexcept {
    sheet_top = top;
    Invalidate();
  }

  explicit LiteMenuBackdrop(WndForm &_dialog) noexcept
    :dialog(_dialog) {}

protected:
  void OnPaint(Canvas &canvas) noexcept override {
    /* the form's translucent background shows through above the sheet
       that carries the tiles */
    if (!HasColors() || IsDithered())
      return;

    PixelRect sheet = GetClientRect();
    sheet.top = sheet_top;
    const int radius = Layout::Scale(18);
    PixelRect rounded = sheet;
    /* the lower corners are below the screen */
    rounded.bottom += 2 * radius;
    FillLiteRoundRect(canvas, rounded, radius, COLOR_DIALOG_BACKGROUND);
  }

  bool OnMouseUp(PixelPoint) noexcept override {
    dialog.SetModalResult(mrCancel);
    return true;
  }
};

/**
 * The main menu of XCSoar Lite: eight large tiles over the darkened
 * map, and a row with "Lock" and "Close".  Every other function is on
 * the settings page.
 */
class LiteMenu final : public WndForm {
public:
  /** one tile; @a action runs after the menu has closed */
  struct Tile {
    const char *label;
    LiteIcon icon;
    Color icon_color;
    void (*action)();
    bool primary = false;
  };

  static constexpr unsigned N_TILES = 8;

  /** "Lock" and "Close" below the tiles */
  static constexpr unsigned N_BUTTONS = 2;

private:
  static const std::array<Tile, N_TILES> tiles;

  LiteMenuBackdrop backdrop{*this};

  boost::container::static_vector<Button, N_TILES + N_BUTTONS> buttons;

  void (*action)() = nullptr;

public:
  explicit LiteMenu(UI::SingleWindow &parent) noexcept;

  /**
   * Show the menu, then run the action of the chosen tile.
   */
  void Run() noexcept;

private:
  void AddButton(const char *label, LiteIcon icon, Color icon_color,
                 LiteTileRenderer::Style style, bool center,
                 void (*_action)()) noexcept;
  void LayoutTiles() noexcept;

  /**
   * Move the focus to the nearest tile in the direction of a cursor
   * key, like on the grid of the former quick menu.
   */
  bool MoveFocus(unsigned key_code) noexcept;
};

const std::array<LiteMenu::Tile, LiteMenu::N_TILES> LiteMenu::tiles{{
  {NC_("Lite menu", "Go to"), LiteIcon::GO, COLOR_WHITE,
   ShowLiteGotoPage, true},
  {NC_("Lite menu", "Landables"), LiteIcon::LANDABLE,
   Color(0x1d, 0x4e, 0xd8),
   ShowLiteLandablesPage},
  {NC_("Lite menu", "Task"), LiteIcon::TASK, Color(0x6d, 0x28, 0xd9),
   ShowLiteTaskPage},
  {NC_("Lite menu", "Glider"), LiteIcon::GLIDER, Color(0x08, 0x91, 0xb2),
   ShowLiteGliderPage},
  {NC_("Lite menu", "Display"), LiteIcon::EYE, Color(0x0f, 0x76, 0x6e),
   ShowLiteDisplayPage},
  {NC_("Lite menu", "My flight"), LiteIcon::CHART, Color(0x43, 0x38, 0xca),
   ShowLiteFlightPage},
  {NC_("Lite menu", "Settings"), LiteIcon::GEAR, Color(0x33, 0x41, 0x55),
   ShowLiteSettingsPage},
  {NC_("Lite menu", "Info"), LiteIcon::INFO, Color(0x47, 0x55, 0x69),
   ShowLiteInfoPage},
}};

LiteMenu::LiteMenu(UI::SingleWindow &parent) noexcept
  :WndForm(UIGlobals::GetDialogLook())
{
  WndForm::Create(parent);
  SetFillsClient(true);

#ifdef ENABLE_OPENGL
  if (HasColors() && !IsDithered()) {
    /* slate at 60 %: the map stays visible behind the tiles */
    client_area.SetBackgroundColor(Color(0x0f, 0x17, 0x2a, 0x99));
    SetTransparent();
  }
#endif

  const auto &look = GetLook();
  for (const auto &tile : tiles)
    AddButton(C_("Lite menu", tile.label), tile.icon, tile.icon_color,
              tile.primary
              ? LiteTileRenderer::Style::PRIMARY
              : LiteTileRenderer::Style::LIGHT,
              false, tile.action);

  AddButton(C_("Lite menu", "Lock"), LiteIcon::LOCK, look.text_color,
            LiteTileRenderer::Style::SOFT, true,
            []{ InputEvents::eventLockScreen(""); });
  AddButton(_("Close"), LiteIcon::CROSS, look.text_color,
            LiteTileRenderer::Style::SOFT, true, nullptr);

  /* created last: the bottom-most child, below the tiles */
  WindowStyle backdrop_style;
  backdrop_style.Hide();
  backdrop.Create(client_area, client_area.GetClientRect(), backdrop_style);

  client_layout_function = [this]{ LayoutTiles(); };
  LayoutTiles();
  backdrop.Show();

  SetKeyDownFunction([this](unsigned key_code){
    return MoveFocus(key_code);
  });
}

bool
LiteMenu::MoveFocus(unsigned key_code) noexcept
{
  int dx = 0, dy = 0;
  switch (key_code) {
  case KEY_LEFT: dx = -1; break;
  case KEY_RIGHT: dx = 1; break;
  case KEY_UP: dy = -1; break;
  case KEY_DOWN: dy = 1; break;
  default: return false;
  }

  const auto focused = std::find_if(buttons.begin(), buttons.end(),
                                    [](const Button &b){
                                      return b.HasFocus();
                                    });
  if (focused == buttons.end()) {
    buttons.front().SetFocus();
    return true;
  }

  const PixelPoint from = focused->GetPosition().GetCenter();

  /* the nearest tile ahead; a sideways offset costs twice as much */
  Button *best = nullptr;
  int best_cost = 0;
  for (auto &b : buttons) {
    const PixelPoint to = b.GetPosition().GetCenter();
    const int ahead = (to.x - from.x) * dx + (to.y - from.y) * dy;
    if (&b == &*focused || ahead <= 0)
      continue;

    const int side = std::abs((to.x - from.x) * dy + (to.y - from.y) * dx);
    const int cost = ahead + 2 * side;
    if (best == nullptr || cost < best_cost) {
      best = &b;
      best_cost = cost;
    }
  }

  if (best != nullptr)
    best->SetFocus();
  return true;
}

void
LiteMenu::AddButton(const char *label, LiteIcon icon, Color icon_color,
                    LiteTileRenderer::Style style, bool center,
                    void (*_action)()) noexcept
{
  const auto &font = GetLook().bold_font;

  WindowStyle button_style;
  button_style.TabStop();

  buttons.emplace_back(client_area, PixelRect{0, 0, 1, 1}, button_style,
                       std::make_unique<LiteTileRenderer>(font, label, icon,
                                                          icon_color, style,
                                                          center),
                       [this, _action]{
                         action = _action;
                         SetModalResult(mrOK);
                       });
}

void
LiteMenu::LayoutTiles() noexcept
{
  const PixelRect rc = client_area.GetClientRect();
  backdrop.Move(rc);

  /* two columns in portrait, four in landscape; the tiles sit at
     the bottom, within reach of the thumb */
  const bool landscape = rc.GetWidth() > rc.GetHeight();
  const unsigned columns = landscape ? 4 : 2;
  const unsigned rows = N_TILES / columns;

  const int margin = Layout::Scale(8);
  /* the prototype's 76 px tiles and 56 px buttons, 10 px apart (the
     gap is the tiles' inset) */
  const unsigned tile_height = std::max(Layout::Scale(60u),
                                        Layout::GetMaximumControlHeight());
  const unsigned button_height = std::max(Layout::Scale(46u),
                                          Layout::GetMaximumControlHeight());

  const int width = std::max(int(rc.GetWidth()) - 2 * margin, 1);
  int bottom = rc.bottom - margin;

  /* the row of "Lock" and "Close", right below the tiles:
     one block, with the same gap everywhere */
  const int buttons_top = bottom - int(button_height);
  for (unsigned i = 0; i < N_BUTTONS; ++i)
    buttons[N_TILES + i].Move({
        rc.left + margin + width * int(i) / int(N_BUTTONS), buttons_top,
        rc.left + margin + width * int(i + 1) / int(N_BUTTONS), bottom});

  bottom = buttons_top;
  const int grid_top = bottom - int(rows * tile_height);
  backdrop.SetSheetTop(grid_top - margin);
  for (unsigned i = 0; i < N_TILES; ++i) {
    const unsigned column = i % columns, row = i / columns;
    buttons[i].Move({
        rc.left + margin + width * int(column) / int(columns),
        grid_top + int(row * tile_height),
        rc.left + margin + width * int(column + 1) / int(columns),
        grid_top + int((row + 1) * tile_height)});
  }
}

void
LiteMenu::Run() noexcept
{
  /* the main action has the focus for the hardware keys */
  if (HasCursorKeys())
    buttons.front().SetFocus();

  const int result = ShowModal();

  /* the tile's dialog or page opens on the map, not on the menu */
  Hide();

  if (result == mrOK && action != nullptr)
    action();
}

void
dlgQuickMenuShowModal(UI::SingleWindow &parent) noexcept
{
  LiteMenu menu(parent);
  menu.Run();
}
