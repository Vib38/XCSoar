// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "TaskMapButtonRenderer.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Engine/Task/Ordered/OrderedTask.hpp"
#include "Formatter/UserUnits.hpp"
#include "Gauge/TaskView.hpp"
#include "Language/Language.hpp"
#include "Look/Colors.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Font.hpp"
#include "Look/MapLook.hpp"
#include "Look/DialogLook.hpp"
#include "Interface.hpp"
#include "UIGlobals.hpp"
#include "Components.hpp"
#include "DataComponents.hpp"

#include <algorithm>

#ifdef ENABLE_OPENGL
#include "ui/canvas/opengl/Scope.hpp"
#endif

static void
DrawTask(Canvas &canvas, const PixelRect rc,
         const MapLook &look, const OrderedTask &task) noexcept
{
  const NMEAInfo &basic = CommonInterface::Basic();
  PaintTask(canvas, rc, task,
            basic.GetLocationOrInvalid(),
            CommonInterface::GetMapSettings(),
            look.task, look.airspace, look.overlay,
            data_components->terrain.get(),
            data_components->airspaces.get(),
            true);
}

/**
 * Nothing to show yet: say so, and what to do.
 */
static void
DrawEmptyTask(Canvas &canvas, const PixelRect &rc) noexcept
{
  const DialogLook &look = UIGlobals::GetDialogLook();
  const Font &title_font = look.bold_font;
  const Font &text_font = look.small_font;
  const char *const title = _("No task yet");
  const char *const text = _("Add a first point: your start.");

  const unsigned gap = 2 * Layout::GetTextPadding();
  const unsigned text_height = title_font.GetHeight() + gap +
    text_font.GetHeight();
  const unsigned icon_size =
    std::min({5 * title_font.GetHeight(), rc.GetWidth() / 3,
        rc.GetHeight() / 3});

  const PixelPoint center = rc.GetCenter();
  int y = center.y - int(icon_size + 2 * gap + text_height) / 2;

  const PixelRect badge =
    PixelRect::Centered({center.x, y + int(icon_size) / 2},
                        {icon_size, icon_size});
  FillLiteRoundRect(canvas, badge, icon_size / 2, COLOR_WHITE);
  DrawLiteIcon(canvas, LiteIcon::ROUTE, badge.GetCenter(),
               icon_size * 3 / 5, COLOR_XCSOAR);
  y += int(icon_size + 2 * gap);

  canvas.SetBackgroundTransparent();
  canvas.SetTextColor(COLOR_BLACK);
  canvas.Select(title_font);
  canvas.DrawText({center.x - int(canvas.CalcTextWidth(title)) / 2, y},
                  title);
  y += int(title_font.GetHeight() + gap);

  canvas.SetTextColor(Color(0x47, 0x55, 0x69));
  canvas.Select(text_font);
  canvas.DrawText({center.x - int(canvas.CalcTextWidth(text)) / 2, y},
                  text);
}

/**
 * The length of the task, large, in a corner of the map.
 */
static void
DrawDistance(Canvas &canvas, const PixelRect &rc,
             const OrderedTask &task) noexcept
{
  if (task.TaskSize() < 2)
    return;

  char text[32];
  FormatUserDistanceSmart(task.GetStats().distance_nominal, text);

  const Font &font = UIGlobals::GetDialogLook().bold_font;
  canvas.Select(font);
  const PixelSize size = canvas.CalcTextSize(text);
  const int padding = 2 * int(Layout::GetTextPadding());
  const PixelPoint origin{rc.left + padding, rc.top + padding};
  DrawLiteTag(canvas, {origin, PixelSize{size.width + 2 * padding,
                                         size.height + padding}});
  canvas.SetBackgroundTransparent();
  canvas.SetTextColor(COLOR_BLACK);
  canvas.DrawText(origin.At(padding, padding / 2), text);
}

bool
TaskMapButtonRenderer::IsEmpty() const noexcept
{
  return task == nullptr || task->IsEmpty();
}

void
TaskMapButtonRenderer::DrawButton(Canvas &canvas, const PixelRect &rc,
                                  ButtonState state) const noexcept
{
  if (task == nullptr) {
    canvas.Clear(UIGlobals::GetDialogLook().background_color);
    return;
  }

  const PixelSize new_size = rc.GetSize();
  if (!IsBufferValid(new_size)) {
    if (!buffer.IsDefined()) {
#ifdef ENABLE_OPENGL
      buffer.Create(new_size);
#else
      buffer.Create(canvas, new_size);
#endif
    } else
      buffer.Grow(new_size);

    size = new_size;

#ifdef ENABLE_OPENGL
    buffer.Begin(canvas);
#endif

    buffer.Clear(UIGlobals::GetDialogLook().background_color);

    const PixelRect map_rc{new_size};
    if (task->IsEmpty())
      DrawEmptyTask(buffer, map_rc);
    else {
      DrawTask(buffer, map_rc, look, *task);
      DrawDistance(buffer, map_rc, *task);
    }

#ifdef ENABLE_OPENGL
    buffer.Commit(canvas);
#endif
  } else {
#ifdef ENABLE_OPENGL
    buffer.CopyTo(canvas);
#endif
  }

#ifndef ENABLE_OPENGL
  canvas.Copy(buffer);
#endif

  if (state == ButtonState::PRESSED) {
#ifdef ENABLE_OPENGL
    const ScopeAlphaBlend alpha_blend;
    canvas.DrawFilledRectangle(rc, COLOR_YELLOW.WithAlpha(80));
#else
    canvas.InvertRectangle(rc);
#endif
  }
}
