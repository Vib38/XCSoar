// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "TaskMapButtonRenderer.hpp"
#include "Renderer/LiteTileRenderer.hpp"
#include "Engine/Task/Ordered/OrderedTask.hpp"
#include "Engine/Task/Ordered/Points/OrderedTaskPoint.hpp"
#include "Formatter/UserUnits.hpp"
#include "Projection/ChartProjection.hpp"
#include "util/StaticString.hxx"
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
 * A small badge next to each point, to match the map with the list:
 * the first letter of "Start" and "Finish", and numbers in between.
 */
static void
DrawPointBadges(Canvas &canvas, const PixelRect &rc,
                const OrderedTask &task) noexcept
{
  /* the same projection as PaintTask() */
  const ChartProjection projection(rc, task.GetTaskProjection(), 1);
  const Font &font = UIGlobals::GetDialogLook().small_font;
  const unsigned size = font.GetHeight() * 5 / 4;
  const PixelPoint middle = rc.GetCenter();

  const auto first_letter = [](const char *text) {
    StaticString<8> s(text);
    s.Truncate(1);
    return s;
  };

  canvas.Select(font);
  canvas.SetBackgroundTransparent();
  canvas.SetTextColor(COLOR_WHITE);

  const unsigned n = task.TaskSize();
  for (unsigned i = 0; i < n; ++i) {
    const auto &tp = task.GetPoint(i);
    StaticString<8> text;
    if (tp.GetType() == TaskPointType::START) {
      text = first_letter(C_("Lite task", "Start"));
      if (n > 1 &&
          task.GetPoint(n - 1).GetType() == TaskPointType::FINISH &&
          task.GetPoint(n - 1).GetLocation() == tp.GetLocation())
        text.AppendFormat("/%s",
                          first_letter(C_("Lite task", "Finish")).c_str());
    } else if (tp.GetType() == TaskPointType::FINISH) {
      if (task.GetPoint(0).GetLocation() == tp.GetLocation())
        /* already on the badge of the start */
        continue;
      text = first_letter(C_("Lite task", "Finish"));
    } else
      text.Format("%u", i);

    /* away from the middle, beside the legs */
    const PixelPoint p = projection.GeoToScreen(tp.GetLocation());
    const unsigned text_width = canvas.CalcTextWidth(text);
    const unsigned width = std::max(size, text_width + size / 2);
    const int dx = int(width / 2 + size / 4) * (p.x < middle.x ? -1 : 1);
    const int dy = int(size / 2) * (p.y < middle.y ? -1 : 1);
    const PixelPoint c{
      std::clamp(p.x + dx, rc.left + int(width / 2), rc.right - int(width / 2)),
      std::clamp(p.y + dy, rc.top + int(size / 2), rc.bottom - int(size / 2)),
    };

    FillLiteRoundRect(canvas, PixelRect::Centered(c, {width, size}),
                      size / 2, COLOR_XCSOAR);
    canvas.DrawText({c.x - int(text_width) / 2, c.y - int(font.GetHeight()) / 2},
                    text);
  }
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
      DrawPointBadges(buffer, map_rc, *task);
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
