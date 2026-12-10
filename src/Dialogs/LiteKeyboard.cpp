// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "LiteKeyboard.hpp"
#include "DialogSettings.hpp"
#include "Asset.hpp"
#include "Form/Button.hpp"
#include "Form/Form.hpp"
#include "Language/Language.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Look/FontDescription.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Screen/Layout.hpp"
#include "UIGlobals.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/event/KeyCode.hpp"
#include "ui/event/TextInput.hpp"
#include "ui/window/PaintWindow.hpp"
#include "util/CharUtil.hxx"
#include "util/StringAPI.hxx"
#include "util/TruncateString.hpp"
#include "util/UTF8.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <list>
#include <string_view>
#include <vector>

namespace {

/** the longest text this keyboard edits, in bytes */
static constexpr size_t MAX_TEXT_SIZE = 256;

/** the keyboard has ten keys in its widest row */
static constexpr unsigned KEYS_PER_ROW = 10;

/**
 * The three rows of letters: from the translation, so that a French
 * pilot gets AZERTY, else QWERTY.
 */
struct LetterRows {
  std::array<std::string_view, 3> rows;
};

/**
 * Does @p layout hold every letter from A to Z exactly once, in three
 * rows separated by "|", none wider than the keyboard?
 */
static bool
SplitLetterRows(std::string_view layout, LetterRows &result) noexcept
{
  bool seen[26]{};
  unsigned row = 0, n = 0;
  size_t row_start = 0;

  for (size_t i = 0; i <= layout.size(); ++i) {
    if (i == layout.size() || layout[i] == '|') {
      if (row >= 3 || i - row_start > KEYS_PER_ROW || i == row_start)
        return false;
      result.rows[row++] = layout.substr(row_start, i - row_start);
      row_start = i + 1;
      continue;
    }

    const char ch = layout[i];
    if (!IsUpperAlphaASCII(ch) || seen[ch - 'A'])
      return false;
    seen[ch - 'A'] = true;
    ++n;
  }

  return row == 3 && n == 26;
}

static LetterRows
GetLetterRows() noexcept
{
  /* TRANSLATORS: the three rows of letters of the on-screen keyboard,
     separated by "|"; every letter from A to Z exactly once, at most
     ten per row, e.g. "AZERTYUIOP|QSDFGHJKLM|WXCVBN" */
  const char *layout = C_("Lite keyboard", "QWERTYUIOP|ASDFGHJKL|ZXCVBNM");

  LetterRows rows;
  if (!SplitLetterRows(layout, rows))
    SplitLetterRows("QWERTYUIOP|ASDFGHJKL|ZXCVBNM", rows);
  return rows;
}

/**
 * The text field: a white card with the label above the text, and a
 * caret after it.
 */
class LiteTextField final : public PaintWindow {
  const Font &label_font, &text_font, &row_font;
  const char *const label;
  const char *const text;

  /** the width of the button on the right of the card */
  unsigned right_margin = 0;

public:
  LiteTextField(const Font &_label_font, const Font &_text_font,
                const Font &_row_font,
                const char *_label, const char *_text) noexcept
    :label_font(_label_font), text_font(_text_font), row_font(_row_font),
     label(_label), text(_text) {}

  void SetRightMargin(unsigned _right_margin) noexcept {
    right_margin = _right_margin;
  }

  [[gnu::pure]]
  unsigned GetMinimumHeight() const noexcept {
    return label_font.GetHeight() + text_font.GetHeight() +
      2 * (GetLiteRowContentInset() - GetLiteTileInset());
  }

protected:
  void OnPaint(Canvas &canvas) noexcept override;
};

void
LiteTextField::OnPaint(Canvas &canvas) noexcept
{
  const PixelRect rc = GetClientRect();

  /* the card of a settings row, without content */
  DrawLiteRow(canvas, rc, LiteRow(), ButtonState::ENABLED,
              row_font, label_font, text_font);

  const bool colours = HasColors() && !IsDithered();
  const int inset = int(GetLiteRowContentInset());
  const int left = rc.left + inset;
  const int right = rc.right - inset - int(right_margin);
  if (right <= left)
    return;

  const int label_height = label_font.GetHeight();
  const int text_height = text_font.GetHeight();
  const int top = rc.GetCenter().y - (label_height + text_height) / 2;

  canvas.SetBackgroundTransparent();

  if (label != nullptr) {
    canvas.Select(label_font);
    canvas.SetTextColor(colours ? COLOR_TEXT_SECONDARY : COLOR_BLACK);
    canvas.DrawClippedText({left, top}, {left, top, right, top + label_height},
                           label);
  }

  /* when the text is wider than the field, show its end, where the
     pilot types */
  canvas.Select(text_font);
  const int caret_width = std::max(Layout::Scale(2), 2);
  const int caret_gap = Layout::Scale(1);
  const int available = right - left - caret_width - caret_gap;
  const char *visible = text;
  int text_width = canvas.CalcTextWidth(visible);
  while (text_width > available && *visible != 0) {
    visible += SequenceLengthUTF8(*visible);
    text_width = canvas.CalcTextWidth(visible);
  }

  const int text_top = top + label_height;
  canvas.SetTextColor(colours ? COLOR_TEXT : COLOR_BLACK);
  canvas.DrawText({left, text_top}, visible);

  const int caret_left = left + text_width + caret_gap;
  canvas.DrawFilledRectangle({caret_left, text_top,
                              caret_left + caret_width,
                              text_top + text_height},
                             colours ? COLOR_XCSOAR : COLOR_BLACK);
}

/**
 * A key with one character: a light tile whose letter follows the
 * "shift" state.
 */
class LiteKeyRenderer final : public ButtonRenderer {
  const Font &font;
  const char ch;
  const bool &upper;

public:
  LiteKeyRenderer(const Font &_font, char _ch, const bool &_upper) noexcept
    :font(_font), ch(_ch), upper(_upper) {}

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override {
    const char caption[2] = {upper ? ToUpperASCII(ch) : ToLowerASCII(ch), 0};
    LiteTileRenderer(font, caption, LiteIcon::NONE, COLOR_TEXT,
                     LiteTileRenderer::Style::LIGHT, true)
      .DrawButton(canvas, rc, state);
  }
};

/**
 * The "shift" key: highlighted while the next letter is a capital.
 */
class LiteShiftRenderer final : public ButtonRenderer {
  const Font &font;
  const bool &upper;

public:
  LiteShiftRenderer(const Font &_font, const bool &_upper) noexcept
    :font(_font), upper(_upper) {}

  void DrawButton(Canvas &canvas, const PixelRect &rc,
                  ButtonState state) const noexcept override {
    using Style = LiteTileRenderer::Style;
    LiteTileRenderer(font, "", LiteIcon::SHIFT, COLOR_TEXT,
                     upper ? Style::PRIMARY : Style::SOFT, true)
      .DrawButton(canvas, rc, state);
  }
};

class LiteKeyboard final : public WndForm {
  struct Key {
    Button *button;

    /** the character it types, or 0 for "shift" and "erase" */
    char ch;

    /** the width in half keys */
    unsigned width;
  };

  char *const text;
  const size_t size;
  const AllowedCharacters allowed;

  /** Space Grotesk, like the values of the Lite pages */
  Font text_font;

  /** the same, a little smaller: "M" and "W" fit a key */
  Font key_font;

  /** the next letter is a capital */
  bool upper;

  Button back, clear, ok;
  LiteTextField field;

  /* a list, because a window must not move in memory */
  std::list<Button> buttons;
  std::array<std::vector<Key>, 5> rows;

  bool landscape = false;

public:
  LiteKeyboard(char *_text, size_t _size, const char *caption,
               AllowedCharacters _allowed) noexcept;

private:
  Button &AddButton(std::unique_ptr<ButtonRenderer> renderer,
                    std::function<void()> callback) noexcept;

  void AddKey(unsigned row, char ch, unsigned width=2) noexcept;

  void Type(unsigned ch) noexcept;
  void Erase() noexcept;
  void Clear() noexcept;
  void ToggleShift() noexcept;

  /** the text changed: redraw it, grey out the keys that cannot
      follow it */
  void Update() noexcept;

  [[gnu::pure]]
  bool IsAllowed(char ch) const noexcept;

  void LayoutKeys() noexcept;

  /**
   * The buttons in the rows the cursor keys move along, top to
   * bottom, each left to right.
   */
  std::vector<std::vector<Button *>> GetFocusRows() noexcept;

  bool MoveFocus(int dx, int dy) noexcept;

protected:
  /* virtual methods from class WndForm */
  void SetDefaultFocus() noexcept override {
    SetFocus();
    ok.SetFocus();
  }

  bool OnAnyKeyDown(unsigned key_code) noexcept override;
};

LiteKeyboard::LiteKeyboard(char *_text, size_t _size, const char *caption,
                           AllowedCharacters _allowed) noexcept
  :WndForm(UIGlobals::GetDialogLook()),
   text(_text), size(_size), allowed(std::move(_allowed)),
   upper(*_text == 0),
   field(UIGlobals::GetDialogLook().small_font, text_font,
         UIGlobals::GetDialogLook().bold_font, caption, _text)
{
  /* the size of the titles of the Lite pages */
  const unsigned text_height = Layout::FontScale(12);
  text_font.Load(FontDescription(std::min(text_height * 2u,
                                          Layout::min_screen_pixels / 16))
                 .WithBold().WithDigits());
  key_font.Load(FontDescription(std::min(text_height * 2u,
                                         Layout::min_screen_pixels / 20))
                .WithBold().WithDigits());

  WndForm::Create(UIGlobals::GetMainWindow());
  SetFillsClient(true);

  const auto &look = GetLook();
  using Style = LiteTileRenderer::Style;

  WindowStyle style;
  style.TabStop();
  back.Create(client_area, {0, 0, 1, 1}, style,
              std::make_unique<LiteTileRenderer>(look.bold_font, "",
                                                 LiteIcon::BACK, COLOR_TEXT,
                                                 Style::LIGHT, true),
              MakeModalResultCallback(mrCancel));

  clear.Create(client_area, {0, 0, 1, 1}, style,
               std::make_unique<LiteTileRenderer>(look.bold_font, "",
                                                  LiteIcon::CROSS,
                                                  COLOR_TEXT, Style::SOFT,
                                                  true),
               [this]{ Clear(); });

  /* created after the clear button: drawn below it */
  field.Create(client_area, {0, 0, 1, 1});

  ok.Create(client_area, {0, 0, 1, 1}, style,
            std::make_unique<LiteTileRenderer>(look.bold_font, _("OK"),
                                               LiteIcon::CHECK, COLOR_TEXT,
                                               Style::PRIMARY, true),
            MakeModalResultCallback(mrOK));

  for (const char ch : std::string_view{"1234567890"})
    AddKey(0, ch);

  const LetterRows letters = GetLetterRows();
  for (unsigned row = 0; row < 2; ++row)
    for (const char ch : letters.rows[row])
      AddKey(row + 1, ch);

  /* "shift" and "erase" share the room the last row of letters
     leaves */
  const unsigned special_width =
    std::max(KEYS_PER_ROW - unsigned(letters.rows[2].size()), 2u);
  rows[3].push_back({&AddButton(std::make_unique<LiteShiftRenderer>
                                (look.bold_font, upper),
                                [this]{ ToggleShift(); }),
                     0, special_width});
  for (const char ch : letters.rows[2])
    AddKey(3, ch);
  rows[3].push_back({&AddButton(std::make_unique<LiteTileRenderer>
                                (look.bold_font, "", LiteIcon::BACKSPACE,
                                 COLOR_TEXT, Style::SOFT, true),
                                [this]{ Erase(); }),
                     0, special_width});

  AddKey(4, '-', 3);
  rows[4].push_back({&AddButton(std::make_unique<LiteTileRenderer>
                                (look.bold_font,
                                 C_("Lite keyboard", "space"),
                                 LiteIcon::NONE, COLOR_TEXT, Style::LIGHT,
                                 true),
                                [this]{ Type(' '); }),
                     ' ', 14});
  AddKey(4, '.', 3);

  SetCharacterFunction([this](unsigned ch){
    if (ch < 0x20 || ch == 0x7f)
      return false;

    Type(ch);
    return true;
  });

  client_layout_function = [this]{ LayoutKeys(); };
  LayoutKeys();
  Update();
}

Button &
LiteKeyboard::AddButton(std::unique_ptr<ButtonRenderer> renderer,
                        std::function<void()> callback) noexcept
{
  WindowStyle style;
  style.TabStop();
  return buttons.emplace_back(client_area, PixelRect{0, 0, 1, 1}, style,
                              std::move(renderer), std::move(callback));
}

void
LiteKeyboard::AddKey(unsigned row, char ch, unsigned width) noexcept
{
  rows[row].push_back({&AddButton(std::make_unique<LiteKeyRenderer>
                                  (key_font, ch, upper),
                                  [this, ch]{
                                    Type(upper ? ch : ToLowerASCII(ch));
                                  }),
                       ch, width});
}

bool
LiteKeyboard::IsAllowed(char ch) const noexcept
{
  if (!allowed)
    return true;

  const char *set = allowed(text);
  return set == nullptr || StringFind(set, ch) != nullptr ||
    StringFind(set, ToUpperASCII(ch)) != nullptr;
}

void
LiteKeyboard::Type(unsigned ch) noexcept
{
  char buffer[8];
  if (ch < 0x80) {
    char c = char(ch);
    if (upper && IsAlphaASCII(c))
      c = ToUpperASCII(c);

    if (!IsAllowed(c))
      return;

    buffer[0] = c;
    buffer[1] = 0;
  } else {
    /* a hardware keyboard may type any character; a filtered text
       (a waypoint search) is ASCII */
    if (allowed)
      return;

    *UnicodeToUTF8(ch, buffer) = 0;
  }

  const size_t length = strlen(text), n = strlen(buffer);
  if (length + n >= size)
    /* full */
    return;

  std::copy_n(buffer, n + 1, text + length);

  /* the shift key holds for one letter, like a phone's */
  if (upper && IsAlphaASCII(buffer[0])) {
    upper = false;
    for (auto &row : rows)
      for (auto &key : row)
        key.button->Invalidate();
  }

  Update();
}

void
LiteKeyboard::Erase() noexcept
{
  size_t length = strlen(text);
  if (length == 0)
    return;

  /* remove the whole last character, not only its last byte */
  do
    --length;
  while (length > 0 && (text[length] & 0xc0) == 0x80);
  text[length] = 0;

  Update();
}

void
LiteKeyboard::Clear() noexcept
{
  text[0] = 0;
  if (!upper)
    ToggleShift();
  Update();

  if (HasCursorKeys() && GetFocusedWindow() == &clear)
    ok.SetFocus();
}

void
LiteKeyboard::ToggleShift() noexcept
{
  upper = !upper;
  for (auto &row : rows)
    for (auto &key : row)
      key.button->Invalidate();
}

void
LiteKeyboard::Update() noexcept
{
  field.Invalidate();
  clear.SetVisible(*text != 0);

  for (auto &row : rows)
    for (auto &key : row)
      if (key.ch != 0)
        key.button->SetEnabled(IsAllowed(key.ch));

  /* the focused key may have been greyed out */
  if (HasCursorKeys()) {
    const Window *focused = GetFocusedWindow();
    if (focused == nullptr || !focused->IsEnabled() ||
        !focused->IsVisible())
      ok.SetFocus();
  }
}

void
LiteKeyboard::LayoutKeys() noexcept
{
  const PixelRect rc = client_area.GetClientRect();
  const int margin = Layout::Scale(8);
  const int left = rc.left + margin, right = rc.right - margin;
  const int top = rc.top + margin, bottom = rc.bottom - margin;

  /* the back button of the Lite pages */
  const int control = std::max(Layout::Scale(36u),
                               Layout::GetMinimumControlHeight());
  const int field_height = std::max(control,
                                    int(field.GetMinimumHeight()));

  landscape = rc.GetWidth() > rc.GetHeight();

  /* the top row: back, the field, and in landscape "OK" */
  const int back_top = top + (field_height - control) / 2;
  back.Move({left, back_top, left + control, back_top + control});

  int field_right = right;
  if (landscape) {
    const int ok_left = right - (right - left) / 4;
    ok.Move({ok_left, back_top, right, back_top + control});
    field_right = ok_left;
  }

  const PixelRect field_rc{left + control, top, field_right,
                           top + field_height};
  field.Move(field_rc);

  /* the clear button sits where a row's "+" sits */
  const int clear_size = std::min(control, field_height) -
    2 * Layout::Scale(3);
  const int clear_right = field_rc.right - int(GetLiteRowContentInset()) +
    int(GetLiteTileInset());
  const int clear_top = field_rc.GetCenter().y - clear_size / 2;
  clear.Move({clear_right - clear_size, clear_top,
              clear_right, clear_top + clear_size});
  field.SetRightMargin(clear_size);

  /* "OK" under the keys in portrait */
  int keys_bottom = bottom;
  if (!landscape) {
    ok.Move({left, bottom - control, right, bottom});
    keys_bottom = bottom - control - margin;
  }

  /* the keys, as high as the space allows, at most twice as high
     as wide; close to the bottom, where the thumbs are */
  const int keys_top = field_rc.bottom + margin;
  const int width = right - left;
  const int max_key_height = std::max(control * 3 / 2,
                                      width / int(KEYS_PER_ROW) * 2);
  const int key_height = std::min((keys_bottom - keys_top) /
                                  int(rows.size()),
                                  max_key_height);
  int y = keys_bottom - key_height * int(rows.size());

  for (auto &row : rows) {
    unsigned row_width = 0;
    for (const auto &key : row)
      row_width += key.width;

    /* positions in half keys, centred */
    unsigned x = (2 * KEYS_PER_ROW - std::min(row_width,
                                              2 * KEYS_PER_ROW)) / 2;
    for (auto &key : row) {
      const int key_left = left + width * int(x) / int(2 * KEYS_PER_ROW);
      x += key.width;
      const int key_right = left + width * int(x) / int(2 * KEYS_PER_ROW);
      key.button->Move({key_left, y, key_right, y + key_height});
    }

    y += key_height;
  }
}

std::vector<std::vector<Button *>>
LiteKeyboard::GetFocusRows() noexcept
{
  std::vector<std::vector<Button *>> result;

  auto &top = result.emplace_back();
  top.push_back(&back);
  top.push_back(&clear);
  if (landscape)
    top.push_back(&ok);

  for (auto &row : rows) {
    auto &r = result.emplace_back();
    for (auto &key : row)
      r.push_back(key.button);
  }

  if (!landscape)
    result.push_back({&ok});

  return result;
}

[[gnu::pure]]
static bool
CanFocus(const Button &button) noexcept
{
  return button.IsVisible() && button.IsEnabled();
}

bool
LiteKeyboard::MoveFocus(int dx, int dy) noexcept
{
  const auto focus_rows = GetFocusRows();
  const Window *focused = GetFocusedWindow();

  int row = -1, column = -1;
  for (unsigned i = 0; i < focus_rows.size() && row < 0; ++i)
    for (unsigned j = 0; j < focus_rows[i].size(); ++j)
      if (focus_rows[i][j] == focused) {
        row = i;
        column = j;
        break;
      }

  if (row < 0) {
    ok.SetFocus();
    return true;
  }

  if (dx != 0) {
    const auto &r = focus_rows[row];
    for (int j = column + dx; j >= 0 && j < int(r.size()); j += dx)
      if (CanFocus(*r[j])) {
        r[j]->SetFocus();
        break;
      }
    return true;
  }

  /* the key above or below that is closest to this one */
  const int x = focused->GetPosition().GetCenter().x;
  for (int i = row + dy; i >= 0 && i < int(focus_rows.size()); i += dy) {
    Button *best = nullptr;
    int best_distance = 0;
    for (Button *b : focus_rows[i]) {
      if (!CanFocus(*b))
        continue;

      const int distance = std::abs(b->GetPosition().GetCenter().x - x);
      if (best == nullptr || distance < best_distance) {
        best = b;
        best_distance = distance;
      }
    }

    if (best != nullptr) {
      best->SetFocus();
      break;
    }
  }

  return true;
}

bool
LiteKeyboard::OnAnyKeyDown(unsigned key_code) noexcept
{
  switch (key_code) {
  case KEY_BACK:
    Erase();
    return true;

  case KEY_LEFT:
    return HasCursorKeys() && MoveFocus(-1, 0);

  case KEY_RIGHT:
    return HasCursorKeys() && MoveFocus(1, 0);

  case KEY_UP:
    return HasCursorKeys() && MoveFocus(0, -1);

  case KEY_DOWN:
    return HasCursorKeys() && MoveFocus(0, 1);
  }

  return WndForm::OnAnyKeyDown(key_code);
}

} // anonymous namespace

bool
LiteTextEntry(char *text, size_t size, const char *caption,
              AllowedCharacters ac) noexcept
{
  /* the same choice as TextEntryDialog(), with this keyboard in
     place of the old one */
  using TextInputStyle = DialogSettings::TextInputStyle;
  const TextInputStyle style =
    UIGlobals::GetDialogSettings().text_input_style;
  if (!HasPointer() || style == TextInputStyle::HighScore ||
      (style == TextInputStyle::Default &&
       UI::TextInput::HasScreenKeyboard()))
    return TextEntryDialog(text, size, caption, std::move(ac));

  if (size == 0)
    return false;

  std::array<char, MAX_TEXT_SIZE> buffer;
  CopyTruncateString(buffer.data(), std::min(size, buffer.size()), text);

  LiteKeyboard keyboard(buffer.data(), std::min(size, buffer.size()),
                        caption, std::move(ac));
  if (keyboard.ShowModal() != mrOK)
    return false;

  std::copy_n(buffer.data(), strlen(buffer.data()) + 1, text);
  return true;
}
