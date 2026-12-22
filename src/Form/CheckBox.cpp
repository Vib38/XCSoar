// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Form/CheckBox.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "ui/window/Window.hpp"
#include "ui/canvas/Canvas.hpp"
#include "ui/event/KeyCode.hpp"
#include "Screen/Layout.hpp"
#include "Form/Button.hpp"
#include "Asset.hpp"
#include "util/Macros.hpp"

#include <algorithm>

void
DrawCheckBox(Canvas &canvas, const DialogLook &look,
             const PixelRect &box_rc,
             bool checked, bool focused, bool pressed,
             bool enabled) noexcept
{
  const auto &cb_look = look.check_box;

  const auto &state_look = enabled
    ? (pressed
       ? cb_look.pressed
       : (focused
          ? cb_look.focused
          : cb_look.standard))
    : cb_look.disabled;

  unsigned box_size = box_rc.right - box_rc.left;

  /* flat: a rounded box with a thin outline, filled with the accent
     colour and a white check mark when checked */
  const bool flat = look.button.flat;
  const Brush white_brush(COLOR_WHITE);
  if (flat) {
    const unsigned radius = box_size / 4;
    const Color accent = enabled
      ? COLOR_XCSOAR
      : COLOR_GRAY;
    const unsigned outline = focused || pressed
      ? std::max(Layout::Scale(2u), 2u)
      : std::max(Layout::ScaleFinePenWidth(1), 1u);

    PixelRect rc = box_rc;
    FillLiteRoundRect(canvas, rc, radius,
                      checked || focused || pressed
                      ? accent
                      : (look.dark_mode
                         ? look.button.standard.border_color
                         : Color(0x94, 0xa3, 0xb8)));
    if (!checked) {
      rc.Grow(-int(outline));
      FillLiteRoundRect(canvas, rc, radius - std::min(radius, outline),
                        look.list.background_color);
    }
  } else {
    canvas.Select(state_look.box_brush);
    canvas.Select(state_look.box_pen);
    canvas.DrawRectangle(box_rc);
  }

  if (checked && box_size > 4) {
    if (flat)
      canvas.Select(white_brush);
    else
      canvas.Select(state_look.check_brush);
    canvas.SelectNullPen();

    BulkPixelPoint check_mark[] = {
      {-8, -2},
      {-3, 6},
      {7, -9},
      {8, -5},
      {-3, 9},
      {-9, 2},
    };

    int center_x = (box_rc.left + box_rc.right) / 2;
    int center_y = (box_rc.top + box_rc.bottom) / 2;

    for (auto &p : check_mark) {
      p.x = (p.x * (int)box_size) / 24 + center_x;
      p.y = (p.y * (int)box_size) / 24 + center_y;
    }

    canvas.DrawPolygon(check_mark, ARRAY_SIZE(check_mark));
  }
}

void
CheckBoxControl::Create(ContainerWindow &parent, const DialogLook &_look,
                        std::string::const_pointer _caption,
                        const PixelRect &rc,
                        const WindowStyle style,
                        Callback _callback) noexcept
{
  checked = dragging = pressed = false;
  look = &_look;
  caption = _caption;

  callback = std::move(_callback);

  PaintWindow::Create(parent, rc, style);
}

void
CheckBoxControl::CreateInDialogForm(ContainerWindow &parent,
                                    const DialogLook &look,
                                    std::string::const_pointer caption,
                                    const PixelRect &rc,
                                    Callback callback) noexcept
{
  WindowStyle style;
  style.Hide();
  style.TabStop();
  Create(parent, look, caption, rc, style, std::move(callback));
}

unsigned
CheckBoxControl::GetMinimumWidth(const DialogLook &look, unsigned height,
                                 std::string::const_pointer caption) noexcept
{
  const unsigned padding = Layout::GetTextPadding();
  return 3 * padding + height + look.check_box.font->TextSize(caption).width;
}

void
CheckBoxControl::SetState(bool value)
{
  if (value == checked)
    return;

  checked = value;
  Invalidate();
}

void
CheckBoxControl::SetPressed(bool value)
{
  if (value == pressed)
    return;

  pressed = value;
  Invalidate();
}

bool
CheckBoxControl::OnClicked() noexcept
{
  if (callback) {
    callback(GetState());
    return true;
  }

  return false;
}

bool
CheckBoxControl::OnKeyCheck(unsigned key_code) const noexcept
{
  switch (key_code) {
  case KEY_RETURN:
    return true;

  default:
    return false;
  }
}

bool
CheckBoxControl::OnKeyDown(unsigned key_code) noexcept
{
  switch (key_code) {
  case KEY_RETURN:
  case KEY_SPACE:
    SetState(!GetState());
    OnClicked();
    return true;
  }

  return PaintWindow::OnKeyDown(key_code);
}

bool
CheckBoxControl::OnMouseMove(PixelPoint p, unsigned keys) noexcept
{
  if (dragging) {
    SetPressed(IsInside(p));
    return true;
  } else
    return PaintWindow::OnMouseMove(p, keys);
}

bool
CheckBoxControl::OnMouseDown([[maybe_unused]] PixelPoint p) noexcept
{
  if (IsTabStop())
    SetFocus();

#ifdef HAVE_VIBRATOR
  PlayHapticFeedback(HapticFeedbackType::PRESS);
#endif

  SetPressed(true);
  SetCapture();
  dragging = true;
  return true;
}

bool
CheckBoxControl::OnMouseUp([[maybe_unused]] PixelPoint p) noexcept
{
  if (!dragging)
    return true;

  dragging = false;
  ReleaseCapture();

  if (!pressed)
    return true;

  SetPressed(false);
  SetState(!GetState());
  OnClicked();
  return true;
}

void
CheckBoxControl::OnSetFocus() noexcept
{
  PaintWindow::OnSetFocus();
  Invalidate();
}

void
CheckBoxControl::OnKillFocus() noexcept
{
  PaintWindow::OnKillFocus();
  Invalidate();
}

void
CheckBoxControl::OnCancelMode() noexcept
{
  dragging = false;
  SetPressed(false);

  PaintWindow::OnCancelMode();
}

void
CheckBoxControl::OnPaint(Canvas &canvas) noexcept
{
  const auto &cb_look = look->check_box;

  const bool focused = HasCursorKeys() && HasFocus();

  if (focused)
    canvas.Clear(cb_look.focus_background_brush);

  const auto &state_look = IsEnabled()
    ? (pressed
       ? cb_look.pressed
       : (focused
          ? cb_look.focused
          : cb_look.standard))
    : cb_look.disabled;

  const unsigned padding = Layout::GetTextPadding();
  const unsigned height = canvas.GetHeight();
  const unsigned width = canvas.GetWidth();
  const unsigned limit = width < height ? width : height;
  /* Unsigned wrap here scales the check mark to the whole screen. */
  const unsigned max_size = limit > 2 * padding ? limit - 2 * padding : 0;

  /* flat: no larger than the text asks for, in the middle of the touch
     area */
  const unsigned size = look->button.flat
    ? std::min(max_size, cb_look.font->GetHeight() * 5 / 4)
    : max_size;

  PixelRect box_rc;
  box_rc.left = int(padding) + int(max_size - size) / 2;
  box_rc.top = int(height - size) / 2;
  box_rc.right = box_rc.left + (int)size;
  box_rc.bottom = box_rc.top + (int)size;
  DrawCheckBox(canvas, *look, box_rc, checked, focused, pressed, IsEnabled());

  canvas.Select(*cb_look.font);
  canvas.SetTextColor(state_look.text_color);
  canvas.SetBackgroundTransparent();

  const PixelPoint caption_position((int)height + 2 * (int)padding,
                                    ((int)height - (int)cb_look.font->GetHeight()) / 2);
  canvas.DrawText(caption_position, caption.c_str());
}
