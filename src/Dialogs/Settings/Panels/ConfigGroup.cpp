// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "ConfigGroup.hpp"
#include "Form/Frame.hpp"
#include "Language/Language.hpp"
#include "Look/Colors.hpp"
#include "Look/DialogLook.hpp"
#include "Screen/Layout.hpp"
#include "UIGlobals.hpp"
#include "Widget/RowFormWidget.hpp"
#include "Widget/Widget.hpp"

#include <algorithm>
#include <vector>

namespace {

class ConfigGroupWidget final : public NullWidget {
  const DialogLook &look;

  struct Section {
    const char *title;
    std::unique_ptr<Widget> widget;
    std::unique_ptr<WndFrame> frame;
  };

  std::vector<Section> sections;

public:
  explicit ConfigGroupWidget(std::initializer_list<ConfigSection> src) noexcept
    :look(UIGlobals::GetDialogLook()) {
    for (const auto &i : src)
      if (i.is_available == nullptr || i.is_available())
        sections.push_back({i.title != nullptr ? gettext(i.title) : nullptr,
            i.load(), nullptr});
  }

  /* virtual methods from Widget */
  PixelSize GetMinimumSize() const noexcept override {
    /* rather scroll than squeeze the rows: they must be hit with a
       glove */
    PixelSize size = GetSqueezedSize();
    size.height = std::max(size.height, GetMaximumSize().height * 4 / 5);
    return size;
  }

  PixelSize GetMaximumSize() const noexcept override {
    PixelSize size{0u, 0u};
    for (const auto &i : sections)
      Append(size, i, i.widget->GetMaximumSize());
    return size;
  }

  void Initialise(ContainerWindow &parent,
                  const PixelRect &rc) noexcept override {
    WindowStyle style;
    style.Hide();

    PixelRect title_rc = rc;
    title_rc.bottom = title_rc.top + int(GetTitleHeight());

    for (auto &i : sections) {
      i.widget->Initialise(parent, rc);
      if (i.title == nullptr)
        continue;

      i.frame = std::make_unique<WndFrame>(parent, look, title_rc, style);
      i.frame->SetFont(look.bold_font);
      i.frame->SetTextColor(COLOR_XCSOAR);
      i.frame->SetVAlignCenter();
      i.frame->SetText(i.title);
    }
  }

  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override {
    for (auto &i : sections)
      i.widget->Prepare(parent, rc);

    for (auto &i : sections)
      if (auto *form = dynamic_cast<RowFormWidget *>(i.widget.get()))
        form->HideSpacers();
  }

  void Unprepare() noexcept override {
    for (auto &i : sections) {
      i.widget->Unprepare();
      i.frame.reset();
    }
  }

  bool Save(bool &changed) noexcept override {
    return std::all_of(sections.begin(), sections.end(),
                       [&changed](auto &i){ return i.widget->Save(changed); });
  }

  bool Click() noexcept override {
    return std::all_of(sections.begin(), sections.end(),
                       [](auto &i){ return i.widget->Click(); });
  }

  void Show(const PixelRect &rc) noexcept override {
    UpdateLayout(rc, [](Widget &widget, const PixelRect &r){
      widget.Show(r);
    });

    for (auto &i : sections)
      if (i.frame != nullptr)
        i.frame->Show();

    /* panels may change their rows in Show() */
    Move(rc);
  }

  bool Leave() noexcept override {
    return std::all_of(sections.begin(), sections.end(),
                       [](auto &i){ return i.widget->Leave(); });
  }

  void Hide() noexcept override {
    for (auto &i : sections) {
      if (i.frame != nullptr)
        i.frame->Hide();
      i.widget->Hide();
    }
  }

  void Move(const PixelRect &rc) noexcept override {
    UpdateLayout(rc, [](Widget &widget, const PixelRect &r){
      widget.Move(r);
    });
  }

  bool SetFocus() noexcept override {
    return std::any_of(sections.begin(), sections.end(),
                       [](auto &i){ return i.widget->SetFocus(); });
  }

  bool HasFocus() const noexcept override {
    return std::any_of(sections.begin(), sections.end(),
                       [](const auto &i){ return i.widget->HasFocus(); });
  }

  bool KeyPress(unsigned key_code) noexcept override {
    return std::any_of(sections.begin(), sections.end(),
                       [key_code](auto &i){
                         return i.widget->HasFocus() &&
                           i.widget->KeyPress(key_code);
                       });
  }

private:
  [[gnu::pure]]
  PixelSize GetSqueezedSize() const noexcept {
    PixelSize size{0u, 0u};
    for (const auto &i : sections)
      Append(size, i, i.widget->GetMinimumSize());
    return size;
  }

  [[gnu::pure]]
  unsigned GetTitleHeight() const noexcept {
    return look.text_font.GetHeight() * 2;
  }

  void Append(PixelSize &size, const Section &section,
              PixelSize child) const noexcept {
    size.width = std::max(size.width, child.width);
    size.height += child.height;
    if (section.title != nullptr)
      size.height += GetTitleHeight();
  }

  /**
   * Align the values of all sections.  This depends on which rows are
   * there now.
   */
  void AlignCaptions() noexcept {
    unsigned width = 0;
    for (auto &i : sections)
      if (const auto *form = dynamic_cast<const RowFormWidget *>(i.widget.get()))
        width = std::max(width, form->GetRecommendedCaptionWidth());
    for (auto &i : sections)
      if (auto *form = dynamic_cast<RowFormWidget *>(i.widget.get()))
        form->SetMinimumCaptionWidth(width);
  }

  template<typename F>
  void UpdateLayout(PixelRect rc, F &&f) noexcept {
    AlignCaptions();

    const unsigned title_height = GetTitleHeight();
    const unsigned min_height = GetSqueezedSize().height;
    const unsigned max_height = GetMaximumSize().height;
    const unsigned elastic = max_height - min_height;
    const unsigned excess =
      std::min(elastic, rc.GetHeight() > min_height
               ? rc.GetHeight() - min_height : 0u);

    int y = rc.top;
    for (auto &i : sections) {
      if (i.frame != nullptr) {
        i.frame->Move({rc.left + int(Layout::GetTextPadding()) * 2, y,
                       rc.right, y + int(title_height)});
        y += int(title_height);
      }

      unsigned height = i.widget->GetMinimumSize().height;
      if (elastic > 0)
        /* all panels grow by the same ratio */
        height += (i.widget->GetMaximumSize().height - height) *
          excess / elastic;
      height = std::max(height, 1u);

      f(*i.widget, PixelRect{rc.left, y, rc.right, y + int(height)});
      y += int(height);
    }
  }
};

} // namespace

std::unique_ptr<Widget>
CreateConfigGroup(std::initializer_list<ConfigSection> sections)
{
  return std::make_unique<ConfigGroupWidget>(sections);
}
