// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "TabWidget.hpp"
#include "Form/TabDisplay.hpp"
#include "UIGlobals.hpp"
#include "Asset.hpp"

#include <algorithm>

TabWidget::Layout::Layout(Orientation orientation, PixelRect rc,
                          const TabDisplay &td, const Widget *e,
                          ExtraMode extra_mode) noexcept
  :extra(rc), pager(rc)
{
  vertical = IsVertical(orientation, rc);

  const Widget *const real_extra = e;
  if (extra_mode != ExtraMode::CORNER)
    e = nullptr;

  if (vertical) {
    unsigned tab_width = td.GetRecommendedColumnWidth();
    if (e != nullptr) {
      const auto extra_size = e->GetMinimumSize();
      if (extra_size.width > tab_width)
        tab_width = extra_size.width;
    }

    tab_display = pager.CutLeftSafe(tab_width);

    if (e != nullptr) {
      auto max_size = e->GetMaximumSize();
      unsigned extra_height = max_size.height;
      unsigned max_height = rc.GetHeight() / 2;
      if (extra_height > max_height)
        extra_height = max_height;

      extra = tab_display.CutTopSafe(extra_height);
    }
  } else {
    unsigned tab_height = td.GetRecommendedRowHeight();
    if (e != nullptr) {
      const auto extra_size = e->GetMinimumSize();
      if (extra_size.height > tab_height)
        tab_height = extra_size.height;
    }

    tab_display = pager.CutTopSafe(tab_height);

    if (e != nullptr) {
      auto max_size = e->GetMaximumSize();
      unsigned extra_width = max_size.width;
      unsigned max_width = rc.GetWidth() / 3;
      if (extra_width > max_width)
        extra_width = max_width;

      extra = tab_display.CutRightSafe(extra_width);
    }
  }

  large_extra = pager;

  if (real_extra != nullptr && extra_mode == ExtraMode::BAND)
    extra = vertical
      ? pager.CutRightSafe(pager.GetWidth() * 3 / 10)
      : pager.CutTopSafe(std::min(pager.GetHeight() / 3,
                                  pager.GetWidth() * 3 / 4));
}

void
TabWidget::SetPositions(const PixelRect &rc, const Layout &layout) noexcept
{
  total_position = rc;
  extra_position = layout.extra;
  large_extra_position = layout.large_extra;
}

void
TabWidget::UpdateExtra(bool was_shown) noexcept
{
  if (extra == nullptr || !visible)
    return;

  if (IsExtraShown()) {
    if (was_shown)
      extra->Move(GetEffectiveExtraPosition());
    else
      extra->Show(GetEffectiveExtraPosition());
  } else if (was_shown)
    extra->Hide();
}

void
TabWidget::SetExtraMode(ExtraMode mode) noexcept
{
  if (mode == extra_mode)
    return;

  const bool was_shown = IsExtraShown();
  extra_mode = mode;

  if (!visible)
    return;

  const Layout layout(orientation, total_position, *tab_display,
                      extra.get(), extra_mode);
  tab_display->UpdateLayout(layout.tab_display, layout.vertical);
  PagerWidget::Move(layout.pager);
  SetPositions(total_position, layout);
  UpdateExtra(was_shown);
}

TabWidget::~TabWidget() noexcept
{
  delete tab_display;
}

void
TabWidget::LargeExtra() noexcept
{
  assert(extra != nullptr);

  if (large_extra)
    return;

  const bool was_shown = IsExtraShown();
  large_extra = true;
  UpdateExtra(was_shown);
}

void
TabWidget::RestoreExtra() noexcept
{
  assert(extra != nullptr);

  if (!large_extra)
    return;

  const bool was_shown = IsExtraShown();
  large_extra = false;
  UpdateExtra(was_shown);
}

void
TabWidget::AddTab(std::unique_ptr<Widget> widget, const char *caption,
                  const MaskedIcon *icon) noexcept
{
  tab_display->Add(caption, icon);
  PagerWidget::Add(std::move(widget));
}

const char *
TabWidget::GetButtonCaption(unsigned i) const noexcept
{
  return tab_display->GetCaption(i);
}

bool
TabWidget::ClickPage(unsigned i) noexcept
{
  if (!PagerWidget::ClickPage(i))
    return false;

  /* switching to a new page by mouse click focuses the first control
     of the page, which is important for devices without touch
     screen */
  PagerWidget::SetFocus();
  return true;
}

bool
TabWidget::NextPage() noexcept
{
  return Next(HasPointer());
}

bool
TabWidget::PreviousPage() noexcept
{
  return Previous(HasPointer());
}

PixelSize
TabWidget::GetMinimumSize() const noexcept
{
  auto size = PagerWidget::GetMinimumSize();
  if (tab_display != nullptr) {
    if (tab_display->IsVertical())
      size.width += tab_display->GetRecommendedColumnWidth();
    else
      size.height += tab_display->GetRecommendedRowHeight();
  }

  return size;
}

PixelSize
TabWidget::GetMaximumSize() const noexcept
{
  auto size = PagerWidget::GetMaximumSize();
  if (tab_display != nullptr) {
    if (tab_display->IsVertical())
      size.width += tab_display->GetRecommendedColumnWidth();
    else
      size.height += tab_display->GetRecommendedRowHeight();
  }

  return size;
}

PixelSize
TabWidget::GetCurrentMaximumSize() const noexcept
{
  auto size = GetCurrentWidget().GetMaximumSize();
  if (tab_display != nullptr) {
    if (tab_display->IsVertical())
      size.width += tab_display->GetRecommendedColumnWidth();
    else
      size.height += tab_display->GetRecommendedRowHeight();
  }

  return size;
}

void
TabWidget::Initialise(ContainerWindow &parent, const PixelRect &rc) noexcept
{
  WindowStyle style;
  style.Hide();

  tab_display = new TabDisplay(*this, UIGlobals::GetDialogLook(),
                               parent, rc, Layout::IsVertical(orientation, rc),
                               style);

  if (extra != nullptr)
    extra->Initialise(parent, rc);

  PagerWidget::Initialise(parent, rc);
}

void
TabWidget::Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept
{
  const Layout layout(orientation, rc, *tab_display, extra.get(), extra_mode);

  tab_display->UpdateLayout(layout.tab_display, layout.vertical);

  PagerWidget::Prepare(parent, layout.pager);

  if (extra != nullptr) {
    SetPositions(rc, layout);
    extra->Prepare(parent, GetEffectiveExtraPosition());
  }
}

void
TabWidget::Unprepare() noexcept
{
  if (extra != nullptr)
    extra->Unprepare();

  PagerWidget::Unprepare();
}

void
TabWidget::Show(const PixelRect &rc) noexcept
{
  const Layout layout(orientation, rc, *tab_display, extra.get(), extra_mode);

  tab_display->UpdateLayout(layout.tab_display, layout.vertical);
  tab_display->Show();

  PagerWidget::Show(layout.pager);

  visible = true;
  SetPositions(rc, layout);
  UpdateExtra(false);
}

void
TabWidget::Hide() noexcept
{
  PagerWidget::Hide();

  if (extra != nullptr && IsExtraShown())
    extra->Hide();

  visible = false;

  tab_display->Hide();
}

void
TabWidget::Move(const PixelRect &rc) noexcept
{
  const Layout layout(orientation, rc, *tab_display, extra.get(), extra_mode);

  tab_display->UpdateLayout(layout.tab_display, layout.vertical);

  PagerWidget::Move(layout.pager);

  SetPositions(rc, layout);
  UpdateExtra(IsExtraShown());
}

bool
TabWidget::SetFocus() noexcept
{
  if (!PagerWidget::SetFocus())
    tab_display->SetFocus();

  return true;
}

bool
TabWidget::HasFocus() const noexcept
{
  return PagerWidget::HasFocus() || tab_display->HasFocus();
}

bool
TabWidget::KeyPress(unsigned key_code) noexcept
{
  // TODO: implement a few hotkeys

  return PagerWidget::KeyPress(key_code);
}

void
TabWidget::OnPageFlipped() noexcept
{
  tab_display->SetCurrentIndex(GetCurrentIndex());
  PagerWidget::OnPageFlipped();
}
