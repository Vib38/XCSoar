// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "PlaneDialogs.hpp"
#include "Dialogs/Error.hpp"
#include "Dialogs/Message.hpp"
#include "Dialogs/WidgetDialog.hpp"
#include "Dialogs/ListPicker.hpp"
#include "Dialogs/TextEntry.hpp"
#include "Dialogs/Settings/FlightSetupWidget.hpp"
#include "Dialogs/Settings/Panels/ConfigGroup.hpp"
#include "Widget/DrawWidget.hpp"
#include "Widget/ListWidget.hpp"
#include "Widget/RowFormWidget.hpp"
#include "Widget/VScrollWidget.hpp"
#include "Form/Button.hpp"
#include "Renderer/TextRowListItemRenderer.hpp"
#include "Renderer/TwoTextRowsRenderer.hpp"
#include "Units/Units.hpp"
#include "Polar/PolarStore.hpp"
#include "Screen/Layout.hpp"
#include "ui/canvas/Canvas.hpp"
#include "Plane/Plane.hpp"
#include "Plane/PlaneGlue.hpp"
#include "Plane/PlaneFileGlue.hpp"
#include "system/FileUtil.hpp"
#include "system/Path.hpp"
#include "LocalPath.hpp"
#include "Repository/FileType.hpp"
#include "Profile/Profile.hpp"
#include "Task/ProtectedTaskManager.hpp"
#include "UIGlobals.hpp"
#include "Look/DialogLook.hpp"
#include "Interface.hpp"
#include "ActionInterface.hpp"
#include "Language/Language.hpp"
#include "util/CharUtil.hxx"
#include "util/StringAPI.hxx"
#include "util/StringCompare.hxx"
#include "Components.hpp"
#include "BackendComponents.hpp"
#include "Device/MultipleDevices.hpp"
#include "Operation/MessageOperationEnvironment.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <string>
#include <vector>
#include <utility>

class PlaneListWidget final
  : public ListWidget {

  struct ListItem {
    StaticString<32> name;
    AllocatedPath path;

    ListItem(std::string_view _name, Path _path) noexcept
      :name(_name), path(_path) {}

    bool operator<(const ListItem &i2) const noexcept {
      return StringCollate(name, i2.name) < 0;
    }
  };

  class PlaneFileVisitor: public File::Visitor
  {
    std::vector<ListItem> &list;

  public:
    PlaneFileVisitor(std::vector<ListItem> &_list) noexcept:list(_list) {}

    void Visit(Path path, Path filename) override {
      std::string_view name{filename.c_str()};
      RemoveSuffix(name, std::string_view{".xcp"});

      list.emplace_back(name, path);
    }
  };

  WidgetDialog *form;
  Button *edit_button, *copy_button, *delete_button, *load_button;

  std::vector<ListItem> list;

  TwoTextRowsRenderer row_renderer;

public:
  void CreateButtons(WidgetDialog &dialog) noexcept;

private:
  void UpdateList() noexcept;
  bool Load(unsigned i, bool edited_active) noexcept;
  bool LoadWithDialog(unsigned i) noexcept;

  void LoadClicked() noexcept;
  void NewClicked() noexcept;
  void EditClicked(bool copy) noexcept;
  void DeleteClicked() noexcept;

public:
  /* virtual methods from class Widget */
  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override;

protected:
  /* virtual methods from ListItemRenderer */
  unsigned OnListResized() noexcept override {
    /* the size of the fonts follows the size of the window */
    const auto &look = UIGlobals::GetDialogLook();
    return row_renderer.CalculateLayout(*look.list.font_bold, look.small_font);
  }

  void OnPaintItem(Canvas &canvas, const PixelRect rc,
                   unsigned idx) noexcept override;

  /* virtual methods from ListCursorHandler */
  bool CanActivateItem([[maybe_unused]] unsigned index) const noexcept override {
    return true;
  }

  void OnActivateItem(unsigned index) noexcept override;
};

void
PlaneListWidget::UpdateList() noexcept
{
  list.clear();

  PlaneFileVisitor pfv(list);
  VisitDataFiles(GetFileTypePatterns(FileType::PLANE), pfv);

  unsigned len = list.size();

  if (len > 0)
    std::sort(list.begin(), list.end());

  ListControl &list_control = GetList();
  list_control.SetLength(len);
  list_control.Invalidate();

  const bool empty = list.empty();
  load_button->SetEnabled(!empty);
  edit_button->SetEnabled(!empty);
  copy_button->SetEnabled(!empty);
  delete_button->SetEnabled(!empty);

  if (form != nullptr)
    form->ResyncButtonPanelSelection();
}

void
PlaneListWidget::CreateButtons(WidgetDialog &dialog) noexcept
{
  form = &dialog;

  dialog.AddButton(_("New"), [this](){ NewClicked(); });
  edit_button = dialog.AddButton(_("Edit"), [this](){ EditClicked(false); });
  copy_button = dialog.AddButton(_("Copy"), [this](){ EditClicked(true); });
  delete_button = dialog.AddButton(C_("Button", "Delete"), [this](){ DeleteClicked(); });
  load_button = dialog.AddButton(_("Activate"), [this](){ LoadClicked(); });
}

void
PlaneListWidget::Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept
{
  const DialogLook &look = UIGlobals::GetDialogLook();
  CreateList(parent, look, rc,
             row_renderer.CalculateLayout(*look.list.font_bold,
                                          look.small_font));
  UpdateList();
}

void
PlaneListWidget::OnPaintItem(Canvas &canvas, const PixelRect rc,
                             unsigned i) noexcept
{
  assert(i < list.size());

  if (Profile::GetPathIsEqual("PlanePath", list[i].path)) {
    StaticString<256> buffer;
    buffer.Format("%s - %s", list[i].name.c_str(), _("Active"));
    row_renderer.DrawFirstRow(canvas, rc, buffer);
  } else
    row_renderer.DrawFirstRow(canvas, rc, list[i].name);

  Path path = list[i].path;
  if (auto relative_path = RelativePath(path); relative_path != nullptr)
    path = relative_path;

  row_renderer.DrawSecondRow(canvas, rc, path.c_str());
}

/**
 * Push the glide polar just loaded.  PutPolar sends only when polar
 * sync is Send, and it sends this plane's coefficients rather than
 * the curve cached from the vario.
 */
static void
SendLoadedPolar(const GlidePolar &polar) noexcept
{
  if (backend_components == nullptr ||
      backend_components->devices == nullptr)
    return;

  /* The fallback stands in for a missing or broken plane profile. */
  if (!polar.IsValid() || polar.IsFallback())
    return;

  MessageOperationEnvironment env;
  backend_components->devices->PutPolar(polar, env);
}

static bool
LoadFile(Path path, bool edited_active) noexcept
{
  ComputerSettings &settings = CommonInterface::SetComputerSettings();

  const bool same_plane = Profile::GetPathIsEqual("PlanePath", path);
  const double previous_empty =
    settings.polar.glide_polar_task.GetEmptyMass();
  const double previous_mtow = settings.plane.max_takeoff_mass;

  if (!PlaneGlue::ReadFile(settings.plane, path))
    return false;

  const double new_empty = settings.plane.empty_mass;
  const bool empty_changed = previous_empty > new_empty + 0.1 ||
                             previous_empty < new_empty - 0.1;
  const double new_mtow = settings.plane.max_takeoff_mass;
  const bool mtow_changed = previous_mtow > new_mtow + 0.1 ||
                            previous_mtow < new_mtow - 0.1;

  Profile::SetPath("PlanePath", path);

  /* Before Synchronize, so SetEmptyMass still sees the previous mass
     and resends ballast only for a real change.  PutEmptyMass keeps
     the vario's curve and replaces the empty mass, which is right
     for an edit of this plane and wrong for a different glider. */
  if (edited_active && empty_changed)
    ActionInterface::SetEmptyMass(new_empty);

  /* After the empty mass, so this polar sentence keeps that change.
     Zero is not a weight the device should store. */
  if (new_mtow > 0 &&
      ((edited_active && mtow_changed) ||
       (!edited_active && !same_plane)))
    ActionInterface::SetMaxTakeoffMass(new_mtow);

  PlaneGlue::Synchronize(settings.plane, settings,
                         settings.polar.glide_polar_task);
  backend_components->SetTaskPolar(settings.polar);

  if (!edited_active && !same_plane)
    SendLoadedPolar(settings.polar.glide_polar_task);

  Profile::Save();

  return true;
}

bool
PlaneListWidget::Load(unsigned i, bool edited_active) noexcept
{
  assert(i < list.size());

  return LoadFile(list[i].path, edited_active);
}

bool
PlaneListWidget::LoadWithDialog(unsigned i) noexcept
{
  bool result = Load(i, false);
  if (!result) {
    const char *title = _("Error");
    StaticString<256> text;
    text.Format(_("Activating plane \"%s\" failed."),
                list[i].name.c_str());
    ShowMessageBox(text, title, MB_OK);
  }

  return result;
}

inline void
PlaneListWidget::LoadClicked() noexcept
{
  if (LoadWithDialog(GetList().GetCursorIndex()))
    form->SetModalResult(mrOK);
}

inline void
PlaneListWidget::NewClicked() noexcept
{
  Plane plane{};

  while (dlgPlaneDetailsShowModal(plane)) {
    if (plane.registration.empty()) {
      ShowMessageBox(_("Please enter the registration of the plane!"),
                  _("Error"), MB_OK);
      continue;
    }

    StaticString<42> filename(plane.registration);
    filename += ".xcp";

    const auto path = LocalPath(AllocatedPath::Build(
      GetFileTypeDefaultDir(FileType::PLANE), filename));

    if (File::Exists(path)) {
      StaticString<256> tmp;
      tmp.Format(_("Plane \"%s\" already exists. "
                   "Overwrite it?"),
                   plane.registration.c_str());
      if (ShowMessageBox(tmp, _("Overwrite"), MB_YESNO) != IDYES)
        continue;
    }

    try {
      PlaneGlue::WriteFile(plane, path);
    } catch (...) {
      ShowError(std::current_exception(), _("Failed to save file."));
      return;
    }

    UpdateList();
    break;
  }
}

void
PlaneListWidget::EditClicked(bool copy) noexcept
{
  assert(GetList().GetCursorIndex() < list.size());

  const unsigned index = GetList().GetCursorIndex();
  const Path old_path = list[index].path;
  const char *old_filename = list[index].name;

  Plane plane;
  PlaneGlue::ReadFile(plane, old_path);

  while (dlgPlaneDetailsShowModal(plane)) {
    if (plane.registration.empty()) {
      ShowMessageBox(_("Please enter the registration of the plane!"),
                  _("Error"), MB_OK);
      continue;
    }

    StaticString<42> filename(plane.registration);
    filename += ".xcp";

    if (copy || filename != old_filename) {
      const auto path = AllocatedPath::Build(old_path.GetParent(),
                                             filename);

      if (File::Exists(path)) {
        StaticString<256> tmp;
        tmp.Format(_("Plane \"%s\" already exists. "
                     "Overwrite it?"),
                     plane.registration.c_str());
        if (ShowMessageBox(tmp, _("Overwrite"), MB_YESNO) != IDYES)
          continue;
      }

      if (!copy)
        File::Delete(old_path);

      try {
        PlaneGlue::WriteFile(plane, path);
      } catch (...) {
        ShowError(std::current_exception(), _("Failed to save file."));
        return;
      }

      if (!copy && Profile::GetPathIsEqual("PlanePath", old_path)) {
        list[index].path = Path(path);
        list[index].name = filename;
        Load(index, true);
      }
    } else {
      try {
        PlaneGlue::WriteFile(plane, old_path);
      } catch (...) {
        ShowError(std::current_exception(), _("Failed to save file."));
        return;
      }

      if (Profile::GetPathIsEqual("PlanePath", old_path))
        Load(index, true);
    }

    UpdateList();
    break;
  }
}

inline void
PlaneListWidget::DeleteClicked() noexcept
{
  assert(GetList().GetCursorIndex() < list.size());

  StaticString<256> tmp;
  StaticString<256> tmp_name(list[GetList().GetCursorIndex()].name.c_str());
  if (tmp_name.length() > 4)
    tmp_name.Truncate(tmp_name.length() - 4);

  tmp.Format(_("Delete plane \"%s\"?"),
             tmp_name.c_str());
  if (ShowMessageBox(tmp, C_("Button", "Delete"), MB_YESNO) != IDYES)
    return;

  File::Delete(list[GetList().GetCursorIndex()].path);
  UpdateList();
}

void
PlaneListWidget::OnActivateItem(unsigned i) noexcept
{
  assert(i < list.size());

  StaticString<256> tmp;
  tmp.Format(_("Activate plane \"%s\"?"),
             list[i].name.c_str());

  if (ShowMessageBox(tmp, " ", MB_YESNO) == IDYES)
    LoadWithDialog(i);
}

/* XCSoar Lite: one page tells which glider is used and changes it */

/** the page shall be built again because there is another glider */
static constexpr int mrPlaneChanged = 100;

/**
 * The glider which is used for all calculations.
 */
class CurrentPlaneWidget final : public DrawWidget {
public:
  CurrentPlaneWidget() noexcept
    :DrawWidget([](Canvas &canvas, const PixelRect &rc){
      Paint(canvas, rc);
    }) {}

  PixelSize GetMinimumSize() const noexcept override {
    const DialogLook &look = UIGlobals::GetDialogLook();
    return {0u, look.heading1_font.GetHeight() +
        look.text_font.GetHeight() + 8 * Layout::GetTextPadding()};
  }

  PixelSize GetMaximumSize() const noexcept override {
    return GetMinimumSize();
  }

private:
  static void Paint(Canvas &canvas, const PixelRect &rc) noexcept;
};

void
CurrentPlaneWidget::Paint(Canvas &canvas, const PixelRect &rc) noexcept
{
  const DialogLook &look = UIGlobals::GetDialogLook();
  const ComputerSettings &settings = CommonInterface::GetComputerSettings();
  const Plane &plane = settings.plane;
  const GlidePolar &polar = settings.polar.glide_polar_task;

  const char *name;
  StaticString<256> details;
  details.clear();

  if (!polar.IsValid() || polar.IsFallback()) {
    name = _("No glider chosen");
    details = _("The calculations use a default glider.");
  } else {
    name = !plane.polar_name.empty() && !plane.polar_name.equals("Custom")
      ? plane.polar_name.c_str()
      : (!plane.type.empty() ? plane.type.c_str() : _("Custom polar"));

    if (!plane.registration.empty())
      details.Format("%s, ", plane.registration.c_str());

    if (plane.empty_mass > 0)
      details.AppendFormat(_("best glide ratio %.0f at %.0f %s"),
                           polar.GetBestLD(),
                           Units::ToUserTaskSpeed(polar.GetVBestLD()),
                           Units::GetTaskSpeedName());
    else
      /* old profiles know the polar, but not the mass */
      details += _("empty mass unknown: choose the glider again");
  }

  const int x = rc.left + int(Layout::GetTextPadding()) * 2 + Layout::Scale(4);
  int y = rc.top + 4 * int(Layout::GetTextPadding());

  canvas.SetBackgroundTransparent();
  canvas.SetTextColor(look.text_color);
  canvas.Select(look.heading1_font);
  canvas.DrawClippedText({x, y}, rc.right - x, name);
  y += int(look.heading1_font.GetHeight());

  canvas.Select(look.text_font);
  canvas.DrawClippedText({x, y}, rc.right - x, details);
}

/**
 * Where the unmodified profile of a glider type is stored.  A file of
 * this name which has become another glider meanwhile (the pilot has
 * entered a registration or another polar) is left alone.
 */
static AllocatedPath
FindModelPath(const PolarStore::Item &item, bool &exists) noexcept
{
  std::string base;
  for (const char *i = item.name; *i != 0; ++i)
    base.push_back(strchr("/\\:*?\"<>|", *i) != nullptr ? '-' : *i);

  const auto dir = LocalPath(GetFileTypeDefaultDir(FileType::PLANE));

  for (unsigned n = 1;; ++n) {
    const auto name = n == 1
      ? fmt::format("{}.xcp", base)
      : fmt::format("{}-{}.xcp", base, n);
    auto path = AllocatedPath::Build(dir, name.c_str());

    exists = File::Exists(path);
    if (!exists)
      return path;

    Plane plane{};
    if (PlaneGlue::ReadFile(plane, path) &&
        plane.registration.empty() && plane.polar_name.equals(item.name))
      return path;
  }
}

static bool
ActivatePlane(Path path, const char *name) noexcept
{
  if (LoadFile(path, false)) {
    /* the water stays in the other glider */
    CommonInterface::SetComputerSettings().polar.ballast_timer_active = false;
    ActionInterface::SetBallastLitres(0);
    return true;
  }

  StaticString<256> text;
  text.Format(_("Activating plane \"%s\" failed."), name);
  ShowMessageBox(text, _("Error"), MB_OK);
  return false;
}

static bool
ActivateModel(const PolarStore::Item &item) noexcept
{
  bool exists;
  const auto path = FindModelPath(item, exists);

  if (!exists) {
    Plane plane{};
    ApplyPolar(plane, item);
    plane.type = item.name;
    plane.dump_time = 120;
    if (plane.handicap == 0)
      plane.handicap = 100;
    if (plane.empty_mass <= 0)
      plane.empty_mass = plane.polar_shape.reference_mass;

    try {
      PlaneGlue::WriteFile(plane, path);
    } catch (...) {
      ShowError(std::current_exception(), _("Failed to save file."));
      return false;
    }
  }

  return ActivatePlane(path, item.name);
}

namespace {

/** an item of the list of gliders */
struct PlaneChoice {
  std::string name;

  /** the profile of a glider of the pilot, or nullptr */
  AllocatedPath path = nullptr;

  /** a built-in glider type, or nullptr */
  const PolarStore::Item *item = nullptr;

  /** is this the glider which is used now? */
  bool current = false;
};

class PlaneChoiceRenderer final : public TextRowListItemRenderer {
  const std::vector<const PlaneChoice *> &list;

public:
  explicit PlaneChoiceRenderer(const std::vector<const PlaneChoice *> &_list) noexcept
    :list(_list) {}

  unsigned OnListResized() noexcept override {
    return CalculateLayout(UIGlobals::GetDialogLook());
  }

  void OnPaintItem(Canvas &canvas, PixelRect rc,
                   unsigned i) noexcept override {
    const auto &choice = *list[i];
    if (choice.item == nullptr)
      rc.right = row_renderer.DrawRightColumn(canvas, rc,
                                              choice.current
                                              ? _("In use")
                                              : _("My glider"));
    row_renderer.DrawTextRow(canvas, rc, choice.name.c_str());
  }
};

class PlaneChoiceVisitor final : public File::Visitor {
  std::vector<PlaneChoice> &list;

public:
  explicit PlaneChoiceVisitor(std::vector<PlaneChoice> &_list) noexcept
    :list(_list) {}

  void Visit(Path path, Path filename) override {
    Plane plane{};
    if (!PlaneGlue::ReadFile(plane, path))
      return;

    const bool current = IsCurrent(plane, path);
    if (!current && plane.registration.empty() && IsModel(plane, filename))
      /* can be found by its type */
      return;

    PlaneChoice choice;
    choice.current = current;
    if (current && plane.registration.empty() && !plane.polar_name.empty() &&
        !plane.polar_name.equals("Custom"))
      choice.name = plane.polar_name.c_str();
    else if (plane.registration.empty()) {
      std::string_view name{filename.c_str()};
      RemoveSuffix(name, std::string_view{".xcp"});
      choice.name = name;
    } else
      choice.name = plane.registration.c_str();

    const char *type = !plane.type.empty()
      ? plane.type.c_str() : plane.polar_name.c_str();
    if (*type != 0 && choice.name != type)
      choice.name += fmt::format(" ({})", type);

    choice.path = path;
    list.emplace_back(std::move(choice));
  }

private:
  static bool IsCurrent(const Plane &plane, Path path) noexcept {
    if (Profile::GetPathIsEqual("PlanePath", path))
      return true;

    /* the profile may spell the same path differently */
    const auto active = Profile::GetPath("PlanePath");
    const Plane &used = CommonInterface::GetComputerSettings().plane;
    return active != nullptr && active.GetBase() == path.GetBase() &&
      used.registration == plane.registration &&
      used.polar_name == plane.polar_name;
  }

  static bool IsModel(const Plane &plane, Path filename) noexcept {
    for (const auto &i : PolarStore::GetAll())
      if (plane.polar_name.equals(i.name)) {
        bool exists;
        const auto path = FindModelPath(i, exists);
        return exists && path.GetBase() == filename;
      }

    return false;
  }
};

} // anonymous namespace

/** ignore case, spaces and dashes: "ask21" finds "ASK-21" */
static std::string
NormalizeName(std::string_view src) noexcept
{
  std::string result;
  for (const char ch : src)
    if (IsAlphaNumericASCII(ch))
      result.push_back(ToLowerASCII(ch));
    else if (!IsASCII(ch))
      result.push_back(ch);
  return result;
}

/** one touch chooses the glider */
class PlanePickerWidget final : public ListPickerWidget {
public:
  using ListPickerWidget::ListPickerWidget;

  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override {
    ListPickerWidget::Prepare(parent, rc);
    GetList().SetActivateOnFirstClick(true);
  }
};

/**
 * @return the list index, mrExtra to search or -1 if cancelled
 */
static int
PickPlane(PlaneChoiceRenderer &renderer,
          unsigned n) noexcept
{
  const DialogLook &look = UIGlobals::GetDialogLook();
  const char *caption = _("Which glider?");

  WidgetDialog dialog(WidgetDialog::Full{}, UIGlobals::GetMainWindow(),
                      look, caption);
  auto *widget = new PlanePickerWidget(n, 0,
                                       renderer.CalculateLayout(look),
                                       renderer, dialog, caption,
                                       nullptr, false);
  dialog.AddButton(_("Search"), mrExtra);
  dialog.AddButton(_("Cancel"), mrCancel);
  dialog.EnableCursorSelection();
  dialog.FinishPreliminary(widget);

  const int result = dialog.ShowModal();
  if (result == mrOK)
    return widget->GetList().GetCursorIndex();

  return result == mrExtra ? mrExtra : -1;
}

/**
 * Let the pilot choose a glider and use it.
 *
 * @return true if another glider was activated
 */
static bool
ChangePlane() noexcept
{
  std::vector<PlaneChoice> choices;
  PlaneChoiceVisitor visitor(choices);
  VisitDataFiles(GetFileTypePatterns(FileType::PLANE), visitor);
  /* the glider in use comes first, then those of the pilot, then all
     types */
  std::sort(choices.begin(), choices.end(), [](const auto &a, const auto &b){
    if (a.current != b.current)
      return a.current;

    return StringCollate(a.name.c_str(), b.name.c_str()) < 0;
  });

  for (const auto &i : PolarStore::GetAll()) {
    PlaneChoice choice;
    choice.name = i.name;
    choice.item = &i;
    choices.emplace_back(std::move(choice));
  }

  StaticString<32> search;
  search.clear();

  while (true) {
    const auto needle = NormalizeName(search.c_str());

    std::vector<const PlaneChoice *> list;
    for (const auto &i : choices)
      if (NormalizeName(i.name).find(needle) != std::string::npos)
        list.push_back(&i);

    if (list.empty()) {
      ShowMessageBox(_("No glider of this name."), _("Search"), MB_OK);
      search.clear();
      continue;
    }

    PlaneChoiceRenderer renderer(list);
    const int result = PickPlane(renderer, list.size());

    if (result == mrExtra) {
      search.clear();
      TextEntryDialog(search, _("Search"));
      continue;
    }

    if (result < 0)
      return false;

    const auto &choice = *list[result];
    if (choice.current)
      return false;

    return choice.item != nullptr
      ? ActivateModel(*choice.item)
      : ActivatePlane(choice.path, choice.name.c_str());
  }
}

/**
 * Edit the profile of the current glider.
 */
static bool
EditCurrentPlane() noexcept
{
  const auto path = Profile::GetPath("PlanePath");
  Plane plane{};
  if (path == nullptr || !PlaneGlue::ReadFile(plane, path) ||
      !dlgPlaneDetailsShowModal(plane))
    return false;

  try {
    PlaneGlue::WriteFile(plane, path);
  } catch (...) {
    ShowError(std::current_exception(), _("Failed to save file."));
    return false;
  }

  return LoadFile(path, true);
}

/** the dialog which is open; the sections have no other way to it */
static WndForm *my_glider_form;

class MyGliderPanel final : public RowFormWidget {
public:
  MyGliderPanel() noexcept:RowFormWidget(UIGlobals::GetDialogLook()) {}

  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override {
    RowFormWidget::Prepare(parent, rc);

    Add(std::make_unique<CurrentPlaneWidget>());

    const auto &polar =
      CommonInterface::GetComputerSettings().polar.glide_polar_task;
    const bool known = polar.IsValid() && !polar.IsFallback();

    AddButton(known ? _("Change glider") : _("Choose my glider"), [](){
      if (ChangePlane())
        my_glider_form->SetModalResult(mrPlaneChanged);
    });

    if (CommonInterface::GetComputerSettings().plane.plane_profile_active)
      AddButton(_("Registration and masses"), [](){
        if (EditCurrentPlane())
          my_glider_form->SetModalResult(mrPlaneChanged);
      });
  }
};

static void
ShowMyGlider() noexcept
{
  const DialogLook &look = UIGlobals::GetDialogLook();

  int result;
  do {
    auto page = CreateConfigGroup({
      { nullptr, []() -> std::unique_ptr<Widget> {
        return std::make_unique<MyGliderPanel>();
      } },
      { N_("Before the flight"), CreateFlightSetupWidget },
    });

    WidgetDialog dialog(WidgetDialog::Full{}, UIGlobals::GetMainWindow(),
                        look, _("My glider"),
                        new VScrollWidget(std::move(page), look));
    dialog.AddButton(_("Close"), mrOK);

    /* the page can be opened again on top of itself by a link */
    WndForm *const previous = std::exchange(my_glider_form, &dialog);
    result = dialog.ShowModal();
    my_glider_form = previous;
  } while (result == mrPlaneChanged);
}

void
dlgPlanesShowModal() noexcept
{
  if (!CommonInterface::GetUISettings().dialog.expert) {
    ShowMyGlider();
    return;
  }

  TWidgetDialog<PlaneListWidget>
    dialog(WidgetDialog::Full{}, UIGlobals::GetMainWindow(),
           UIGlobals::GetDialogLook(),
           _("Planes"));
  dialog.SetWidget();
  dialog.GetWidget().CreateButtons(dialog);
  dialog.AddButton(_("Close"), mrOK);
  /* Like Alternates: list cursor picks the plane; Left/Right arm an
     action (New/Edit/…); Enter runs it. */
  dialog.EnableCursorSelection();

  dialog.ShowModal();
}
