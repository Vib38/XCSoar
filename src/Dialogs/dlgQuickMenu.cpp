// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Asset.hpp"
#include "Dialogs/Dialogs.h"
#include "Dialogs/LitePages.hpp"
#include "Form/Button.hpp"
#include "Form/GridView.hpp"
#include "Input/InputEvents.hpp"
#include "Language/Language.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Math/Util.hpp"
#include "Menu/ButtonLabel.hpp"
#include "Menu/MenuData.hpp"
#include "Renderer/ButtonRenderer.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Renderer/TextRenderer.hpp"
#include "Screen/Layout.hpp"
#include "UIGlobals.hpp"
#include "Widget/WindowWidget.hpp"
#include "WidgetDialog.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/window/PaintWindow.hpp"
#include "ui/event/KeyCode.hpp"
#include "util/StaticString.hxx"

#include <boost/container/static_vector.hpp>
#include <array>
#include <cstdlib>
#include <memory>

class QuickMenuButtonRenderer final : public ButtonRenderer {
  const DialogLook &look;

  TextRenderer text_renderer;

  const StaticString<64> caption;

public:
  explicit QuickMenuButtonRenderer(const DialogLook &_look,
                                   const char *_caption) noexcept
    :look(_look), caption(_caption) {
    text_renderer.SetCenter();
    text_renderer.SetVCenter();
    text_renderer.SetControl();
  }

  [[gnu::pure]]
  unsigned GetMinimumButtonWidth() const noexcept override;

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override;
};

unsigned
QuickMenuButtonRenderer::GetMinimumButtonWidth() const noexcept
{
  return 2 * Layout::GetTextPadding() + look.button.font->TextSize(caption).width;
}

void
QuickMenuButtonRenderer::DrawButton(Canvas &canvas, const PixelRect &rc,
                                    ButtonState state) const noexcept
{
  if (HasColors() && !IsDithered() && state != ButtonState::DISABLED) {
    /* XCSoar Lite: each entry is a rounded white card; unavailable
       ones have none, so they recede */
    PixelRect card = rc;
    card.Grow(-int(Layout::Scale(2)));

    Color background = COLOR_WHITE;
    if (state == ButtonState::PRESSED)
      background = look.list.pressed.background_color;
    else if (state == ButtonState::FOCUSED)
      background = look.focused.background_color;

    FillLiteRoundRect(canvas, card, Layout::Scale(10), background);
  }

  switch (state) {
  case ButtonState::PRESSED:
    if (!HasColors() || IsDithered())
      canvas.DrawFilledRectangle(rc, look.list.pressed.background_color);
    canvas.SetTextColor(look.list.pressed.text_color);
    break;

  case ButtonState::FOCUSED:
    if (!HasColors() || IsDithered())
      canvas.DrawFilledRectangle(rc, look.focused.background_color);
    canvas.SetTextColor(look.focused.text_color);
    break;

  case ButtonState::SELECTED:
  case ButtonState::ENABLED:
    canvas.SetTextColor(look.text_color);
    break;

  case ButtonState::DISABLED:
    canvas.SetTextColor(look.button.disabled.color);
    break;
  }

  canvas.Select(*look.button.font);
  canvas.SetBackgroundTransparent();

  text_renderer.Draw(canvas, rc, caption);
}

class QuickMenu final : public WindowWidget {
  WndForm &dialog;
  const Menu &menu;

  boost::container::static_vector<Button, GridView::MAX_ITEMS> buttons;

  unsigned row_height = 0;
  unsigned titlebar_height = 0;
  unsigned column_width = 0;

  Button *previous_button = nullptr;
  Button *next_button = nullptr;

  static constexpr unsigned MIN_COLUMNS = 3;
  static constexpr unsigned DESIRED_COLUMNS = 3;
  static const unsigned DESIRED_COLUMN_WIDTH;

  void CalculateColumnWidth(unsigned available_width) noexcept;
  PixelRect CalculateConstrainedGridRect(const PixelRect &rc) const noexcept;

public:
  unsigned clicked_event;

  QuickMenu(WndForm &_dialog, const Menu &_menu) noexcept
    :dialog(_dialog), menu(_menu) {}

  auto &GetWindow() noexcept {
    return (GridView &)WindowWidget::GetWindow();
  }

  void NavigatePage(GridView::Direction direction) noexcept;
  void UpdateCaption() noexcept;
  void SetNavigationButtons(Button *prev, Button *next) noexcept {
    previous_button = prev;
    next_button = next;
  }

  bool Focus() noexcept {
    return SetFocus();
  }

  bool IsWindowReady() const noexcept {
    return IsDefined();
  }

protected:
  /* virtual methods from class Widget */
  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override;
  void Show(const PixelRect &rc) noexcept override;
  void Move(const PixelRect &rc) noexcept override;
  bool SetFocus() noexcept override;
  bool KeyPress(unsigned key_code) noexcept override;
};
void
QuickMenu::Prepare(ContainerWindow &parent, [[maybe_unused]] const PixelRect &rc) noexcept
{
  WindowStyle grid_view_style;
  grid_view_style.ControlParent();
  grid_view_style.Hide();

  const auto &dialog_look = UIGlobals::GetDialogLook();

  const auto &font = *dialog_look.button.font;

  titlebar_height = dialog_look.caption.font->GetHeight();

  PixelRect client_rc = dialog.GetClientAreaWindow().GetClientRect();
  const unsigned original_height = client_rc.GetHeight();
  if (original_height > titlebar_height) {
    client_rc.bottom = client_rc.top + (original_height - titlebar_height);
  }

  const unsigned available_width = client_rc.GetWidth();
  unsigned num_cols = std::max(MIN_COLUMNS,
                                std::min(DESIRED_COLUMNS,
                                        available_width / DESIRED_COLUMN_WIDTH));
  if (num_cols == 0) num_cols = 1;
  column_width = available_width / num_cols;

  row_height =
    std::max(2 * (Layout::GetTextPadding() + font.GetHeight()),
             Layout::GetMaximumControlHeight());

  const PixelRect constrained_grid_rc = CalculateConstrainedGridRect(client_rc);
  auto grid_view = std::make_unique<GridView>();
  grid_view->Create(parent, constrained_grid_rc, grid_view_style,
                    column_width, row_height);

  WindowStyle buttonStyle;
  buttonStyle.TabStop();

  grid_view->RefreshLayout();

  for (unsigned i = 0; i < menu.MAX_ITEMS; ++i) {
    if (buttons.size() >= buttons.max_size())
      continue;

    const auto &menuItem = menu[i];
    if (!menuItem.IsDefined())
      continue;

    char buffer[100];
    const auto expanded =
      ButtonLabel::Expand(menuItem.label, std::span{buffer});
    if (!expanded.visible)
      continue;

    PixelRect button_rc;
    button_rc.left = 0;
    button_rc.top = 0;
    button_rc.right = Layout::Scale(80);
    button_rc.bottom = Layout::Scale(30);

    auto &button = buttons.emplace_back(*grid_view, button_rc, buttonStyle,
                                        std::make_unique<QuickMenuButtonRenderer>(dialog_look,
                                                                                  expanded.text),
                                        [this, &menuItem](){
                                          clicked_event = menuItem.event;
                                          dialog.SetModalResult(mrOK);
                                        });
    button.SetEnabled(expanded.enabled);

    grid_view->AddItem(button);
  }

  grid_view->RefreshLayout();

  SetWindow(std::move(grid_view));
  UpdateCaption();
}

const unsigned QuickMenu::DESIRED_COLUMN_WIDTH = Layout::PtScale(160);

void
QuickMenu::CalculateColumnWidth(unsigned available_width) noexcept
{
  unsigned num_cols = std::max(MIN_COLUMNS,
                               std::min(DESIRED_COLUMNS,
                                       available_width / DESIRED_COLUMN_WIDTH));
  if (num_cols == 0) num_cols = 1;
  column_width = available_width / num_cols;
}

void
QuickMenu::NavigatePage(GridView::Direction direction) noexcept
{
  if (!IsWindowReady())
    return;
  auto &grid_view = GetWindow();
  grid_view.RefreshLayout();
  grid_view.ShowNextPage(direction);
  Focus();
  UpdateCaption();
}

PixelRect
QuickMenu::CalculateConstrainedGridRect(const PixelRect &rc) const noexcept
{
  if (row_height == 0)
    return rc;

  const unsigned available_height = rc.GetHeight();
  const unsigned constrained_height = available_height > row_height / 2
    ? available_height - row_height / 2
    : available_height;
  return PixelRect(0, 0, std::max(1u, rc.GetWidth()),
                    std::max(1u, constrained_height));
}

void
QuickMenu::Show(const PixelRect &rc) noexcept
{
  CalculateColumnWidth(rc.GetWidth());

  const PixelRect constrained_rc = CalculateConstrainedGridRect(rc);
  WindowWidget::Show(constrained_rc);

  auto &grid_view = GetWindow();
  grid_view.SetColumnWidth(column_width);
  grid_view.RefreshLayout();

  UpdateCaption();
}

void
QuickMenu::Move(const PixelRect &rc) noexcept
{
  CalculateColumnWidth(rc.GetWidth());

  const PixelRect constrained_rc = CalculateConstrainedGridRect(rc);
  WindowWidget::Move(constrained_rc);

  auto &grid_view = GetWindow();
  grid_view.SetColumnWidth(column_width);
  grid_view.RefreshLayout();

  UpdateCaption();
}



void
QuickMenu::UpdateCaption() noexcept
{
  auto &grid_view = GetWindow();
  StaticString<64> buffer;
  unsigned pageSize = grid_view.GetNumColumns() * grid_view.GetNumRows();
  unsigned lastPage = std::max<unsigned>(1, DivideRoundUp(buttons.size(), pageSize));
  unsigned currentPage = std::min(grid_view.GetCurrentPage(), lastPage - 1u);

  if (lastPage > 1) {
    buffer.Format("%s  %d/%d", C_("Lite menu", "All functions"),
                  currentPage + 1, lastPage);
  } else {
    buffer = C_("Lite menu", "All functions");
  }
  dialog.SetCaption(buffer);

  if (previous_button != nullptr) {
    previous_button->SetEnabled(lastPage > 1);
  }
  if (next_button != nullptr) {
    next_button->SetEnabled(lastPage > 1);
  }
}

bool
QuickMenu::SetFocus() noexcept
{
  auto &grid_view = GetWindow();

  grid_view.RefreshLayout();

  unsigned numColumns = grid_view.GetNumColumns();
  unsigned numRows = grid_view.GetNumRows();
  unsigned pageSize = numColumns * numRows;
  unsigned lastPage = buttons.size() > 0
    ? DivideRoundUp(buttons.size(), pageSize) - 1
    : 0;
  unsigned currentPage = std::min(grid_view.GetCurrentPage(), lastPage);
  unsigned currentPageSize = currentPage == lastPage
    ? buttons.size() % pageSize
    : pageSize;
  if (currentPageSize == 0 && buttons.size() > 0)
    currentPageSize = pageSize;
  
  unsigned maxRowsOnPage = DivideRoundUp(currentPageSize, numColumns);
  unsigned centerCol = numColumns / 2;
  unsigned centerRow = maxRowsOnPage / 2;

  const unsigned pageStart = currentPage * pageSize;
  const unsigned pageEnd = std::min(pageStart + currentPageSize, (unsigned)buttons.size());
  unsigned focusIndex = buttons.size(); // not found

  auto is_focusable = [](const Button &b) noexcept {
    return b.IsVisible() && b.IsEnabled() && b.IsTabStop();
  };

  auto manhattan = [numColumns, pageSize](unsigned idx, unsigned cCol, unsigned cRow) noexcept {
    unsigned pagePos = idx % pageSize;
    unsigned col = pagePos % numColumns;
    unsigned row = pagePos / numColumns;
    return std::abs((int)col - (int)cCol) + std::abs((int)row - (int)cRow);
  };

  int bestDist = INT_MAX;
  for (unsigned i = pageStart; i < pageEnd; ++i) {
    if (!is_focusable(buttons[i]))
      continue;
    int dist = manhattan(i, centerCol, centerRow);
    if (dist < bestDist) {
      bestDist = dist;
      focusIndex = i;
      if (dist == 0) break; // perfect center, stop searching
    }
  }

  if (focusIndex >= buttons.size()) {
    for (unsigned page = 0; page <= lastPage; ++page) {
      unsigned pStart = page * pageSize;
      unsigned pSize = page == lastPage ? buttons.size() % pageSize : pageSize;
      if (pSize == 0 && buttons.size() > 0)
        pSize = pageSize;
      unsigned pEnd = std::min(pStart + pSize, (unsigned)buttons.size());
      for (unsigned i = pStart; i < pEnd; ++i) {
        if (is_focusable(buttons[i])) {
          while (grid_view.GetCurrentPage() != page) {
            if (grid_view.GetCurrentPage() < page)
              grid_view.ShowNextPage(GridView::Direction::RIGHT);
            else
              grid_view.ShowNextPage(GridView::Direction::LEFT);
          }
          buttons[i].SetFocus();
          return true;
        }
      }
    }
    return false;
  }

  buttons[focusIndex].SetFocus();
  return true;
}

bool
QuickMenu::KeyPress(unsigned key_code) noexcept
{
  auto &grid_view = GetWindow();

  switch (key_code) {
  case KEY_LEFT:
    grid_view.MoveFocus(GridView::Direction::LEFT);
    break;

  case KEY_RIGHT:
    grid_view.MoveFocus(GridView::Direction::RIGHT);
    break;

  case KEY_UP:
    grid_view.MoveFocus(GridView::Direction::UP);
    break;

  case KEY_DOWN:
    grid_view.MoveFocus(GridView::Direction::DOWN);
    break;

  case KEY_MENU:
    grid_view.ShowNextPage();
    SetFocus();
    break;

  default:
    return false;
  }

  UpdateCaption();
  return true;
}

class QuickMenuDialog final : public WidgetDialog {
  QuickMenu *quick_menu_widget = nullptr;

public:
  QuickMenuDialog(Full, UI::SingleWindow &parent, const DialogLook &look,
                  const char *caption) noexcept
    :WidgetDialog(Full{}, parent, look, caption) {}

  template<typename... Args>
  void SetWidget(Args&&... args) {
    auto widget = std::make_unique<QuickMenu>(std::forward<Args>(args)...);
    quick_menu_widget = widget.get();
    FinishPreliminary(std::move(widget));
  }

  // Intentionally hides WidgetDialog::GetWidget() to return QuickMenu&
  // instead of Widget& for type-specific behavior
  QuickMenu &GetWidget() noexcept {
    return *quick_menu_widget;
  }

  // Intentionally hides WndForm::ShowModal() to provide custom modal
  // behavior with auto-sizing and button layout
  int ShowModal() {
    if (IsAutoSize())
      AutoSize();
    else
      widget.Move(buttons.BottomLayout());

    widget.Show();
    int result = WndForm::ShowModal();
    widget.Hide();
    return result;
  }

protected:
  void OnResize(PixelSize new_size) noexcept override {
    WndForm::OnResize(new_size);

    if (IsAutoSize())
      return;

    widget.Move(buttons.BottomLayout());
  }
};

static int
ShowQuickMenu(UI::SingleWindow &parent, const Menu &menu) noexcept
{
  const auto &dialog_look = UIGlobals::GetDialogLook();

  QuickMenuDialog dialog(WidgetDialog::Full{},
                         parent,
                         dialog_look, nullptr);

  dialog.SetWidget(dialog, menu);

  dialog.PrepareWidget();

  auto &quick_menu = dialog.GetWidget();
  Button *prev_button = dialog.AddSymbolButton("<", [&quick_menu]() {
    quick_menu.NavigatePage(GridView::Direction::LEFT);
  });

  Button *next_button = dialog.AddSymbolButton(">", [&quick_menu]() {
    quick_menu.NavigatePage(GridView::Direction::RIGHT);
  });

  dialog.AddButton(_("Close"), mrCancel);

  quick_menu.SetNavigationButtons(prev_button, next_button);

  quick_menu.UpdateCaption();
  
  if (dialog.ShowModal() != mrOK)
    return -1;

  return dialog.GetWidget().clicked_event;
}

/**
 * Tapping the darkened map around the tiles closes the menu.
 */
class LiteMenuBackdrop final : public PaintWindow {
  WndForm &dialog;

public:
  explicit LiteMenuBackdrop(WndForm &_dialog) noexcept
    :dialog(_dialog) {}

protected:
  void OnPaint(Canvas &) noexcept override {
    /* the form's translucent background shows through */
  }

  bool OnMouseUp(PixelPoint) noexcept override {
    dialog.SetModalResult(mrCancel);
    return true;
  }
};

/**
 * The main menu of XCSoar Lite: eight large tiles over the darkened
 * map, and a row with "Lock", "More" (the full #QuickMenu) and
 * "Close".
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

private:
  static const std::array<Tile, N_TILES> tiles;

  LiteMenuBackdrop backdrop{*this};

  boost::container::static_vector<Button, N_TILES + 3> buttons;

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
};

const std::array<LiteMenu::Tile, LiteMenu::N_TILES> LiteMenu::tiles{{
  {NC_("Lite menu", "Go to"), LiteIcon::GO, COLOR_WHITE,
   []{ InputEvents::eventGotoLookup(""); }, true},
  {NC_("Lite menu", "Landables"), LiteIcon::LANDABLE,
   Color(0x1d, 0x4e, 0xd8),
   []{ InputEvents::eventSetup("Alternates"); }},
  {NC_("Lite menu", "Task"), LiteIcon::TASK, Color(0x6d, 0x28, 0xd9),
   []{ InputEvents::eventCalculator(""); }},
  {NC_("Lite menu", "Glider"), LiteIcon::GLIDER, Color(0x08, 0x91, 0xb2),
   ShowLiteGliderPage},
  {NC_("Lite menu", "Display"), LiteIcon::EYE, Color(0x0f, 0x76, 0x6e),
   ShowLiteDisplayPage},
  {NC_("Lite menu", "My flight"), LiteIcon::CHART, Color(0x43, 0x38, 0xca),
   []{ InputEvents::eventAnalysis(""); }},
  {NC_("Lite menu", "Settings"), LiteIcon::GEAR, Color(0x33, 0x41, 0x55),
   []{ InputEvents::eventSetup("System"); }},
  {NC_("Lite menu", "Info"), LiteIcon::INFO, Color(0x47, 0x55, 0x69),
   []{ InputEvents::eventStatus("all"); }},
}};

static void
ShowFullQuickMenu() noexcept;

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
            LiteTileRenderer::Style::LIGHT, true,
            []{ InputEvents::eventLockScreen(""); });
  AddButton(_("More"), LiteIcon::GRID, look.text_color,
            LiteTileRenderer::Style::LIGHT, true,
            ShowFullQuickMenu);
  AddButton(_("Close"), LiteIcon::NONE, COLOR_WHITE,
            LiteTileRenderer::Style::DARK, true, nullptr);

  /* created last: the bottom-most child, below the tiles */
  WindowStyle backdrop_style;
  backdrop_style.Hide();
  backdrop.Create(client_area, client_area.GetClientRect(), backdrop_style);

  client_layout_function = [this]{ LayoutTiles(); };
  LayoutTiles();
  backdrop.Show();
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
  const unsigned tile_height = std::max(Layout::Scale(48u),
                                        Layout::GetMaximumControlHeight());
  const unsigned button_height = std::max(Layout::Scale(36u),
                                          Layout::GetMaximumControlHeight());

  const int width = std::max(int(rc.GetWidth()) - 2 * margin, 1);
  int bottom = rc.bottom - margin;

  /* the row of "Lock", "More" and "Close", right below the tiles:
     one block, with the same gap everywhere */
  const int buttons_top = bottom - int(button_height);
  for (unsigned i = 0; i < 3; ++i)
    buttons[N_TILES + i].Move({
        rc.left + margin + width * int(i) / 3, buttons_top,
        rc.left + margin + width * int(i + 1) / 3, bottom});

  bottom = buttons_top;
  const int grid_top = bottom - int(rows * tile_height);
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

  if (ShowModal() == mrOK && action != nullptr)
    action();
}

static void
ShowFullQuickMenu() noexcept
{
  const auto *menu = InputEvents::GetMenu("RemoteStick");
  if (menu == nullptr)
    return;

  const int event = ShowQuickMenu(UIGlobals::GetMainWindow(), *menu);
  if (event >= 0)
    InputEvents::ProcessEvent(event);
}

void
dlgQuickMenuShowModal(UI::SingleWindow &parent) noexcept
{
  LiteMenu menu(parent);
  menu.Run();
}
