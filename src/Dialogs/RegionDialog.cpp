// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "RegionDialog.hpp"

#ifdef HAVE_DOWNLOAD_MANAGER

#include "DownloadFileModal.hpp"
#include "Error.hpp"
#include "ListPicker.hpp"
#include "Message.hpp"
#include "WidgetDialog.hpp"
#include "Form/DataField/Enum.hpp"
#include "Language/Language.hpp"
#include "LocalPath.hpp"
#include "LogFile.hpp"
#include "Look/DialogLook.hpp"
#include "Profile/Keys.hpp"
#include "Profile/Profile.hpp"
#include "Renderer/TextRowRenderer.hpp"
#include "Repository/CountryName.hpp"
#include "Repository/FileRepository.hpp"
#include "Repository/FileType.hpp"
#include "Repository/Glue.hpp"
#include "UIGlobals.hpp"
#include "Widget/RowFormWidget.hpp"
#include "net/http/DownloadManager.hpp"
#include "system/FileUtil.hpp"
#include "util/CharUtil.hxx"
#include "util/StringAPI.hxx"

#include <algorithm>
#include <cstring>
#include <string>

namespace {

struct Country {
  std::string code;
  const char *name;
};

[[gnu::pure]]
bool
IsRegionFile(const AvailableFile &file) noexcept
{
  return file.IsValid() &&
    (file.type == FileType::MAP || file.type == FileType::WAYPOINT ||
     file.type == FileType::AIRSPACE);
}

[[gnu::pure]]
bool
Contains(const AvailableFile &file, const char *needle) noexcept
{
  return file.name.find(needle) != file.name.npos;
}

std::vector<Country>
FindCountries(const FileRepository &repository)
{
  std::vector<Country> countries;

  for (const auto &file : repository) {
    if (!IsRegionFile(file) || file.area.empty())
      continue;

    std::string code;
    for (const char *p = file.GetArea(); *p != '\0'; ++p)
      code.push_back(ToLowerASCII(*p));

    if (std::any_of(countries.begin(), countries.end(),
                    [&](const Country &c){ return c.code == code; }))
      continue;

    if (const char *name = GetCountryName(code); name != nullptr)
      countries.push_back({std::move(code), gettext(name)});
  }

  std::sort(countries.begin(), countries.end(),
            [](const Country &a, const Country &b){
              return StringCollate(a.name, b.name) < 0;
            });
  return countries;
}

/**
 * The name of a file without what the pilot already knows: country,
 * kind of file and extension.
 */
std::string
MakeLabel(const AvailableFile &file)
{
  std::string s = file.name;

  if (const auto dot = s.find('.'); dot != s.npos)
    s.erase(dot);

  for (const char *kind : {"-WPT-", "-ASP-"})
    if (const auto i = s.find(kind); i != s.npos && i <= 3)
      s.erase(0, i + 5);

  if (file.type == FileType::MAP) {
    /* FRA_ALPS: the country is known */
    if (!file.area.empty())
      if (const auto i = s.find('_'); i != s.npos && i <= 3)
        s.erase(0, i + 1);

    if (s.starts_with("FULL"))
      s.replace(0, 4, _("Whole country"));
  }

  /* names in English in the repository */
  for (const auto &[from, to] : {
      std::pair{"mountain-passes", N_("Passes")},
      std::pair{"mountain-peaks", N_("Peaks")},
    })
    if (const auto i = s.find(from); i != s.npos) {
      s.replace(i, std::strlen(from), gettext(to));
      if (const auto j = s.find("-PlaneurNet"); j != s.npos)
        s.erase(j);
    }

  if (const auto i = s.find("guide-des-aires-de-securite"); i != s.npos)
    s.replace(i, std::strlen("guide-des-aires-de-securite"),
              "Aires de sécurité");

  if (const auto i = s.find("Alps"); i != s.npos)
    s.replace(i, 4, C_("Region", "Alps"));

  bool high_resolution = false;
  if (const auto i = s.find("_HighRes"); i != s.npos) {
    s.erase(i);
    high_resolution = true;
  }

  for (char &ch : s)
    if (ch == '_' || ch == '-')
      ch = ' ';

  if (!s.empty())
    s.front() = ToUpperASCII(s.front());

  if (high_resolution) {
    s += " (";
    s += _("high resolution, larger");
    s += ")";
  }

  return s;
}

/**
 * Which file is proposed, of those with the same purpose?  Higher is
 * better; the pilot sees the choice and can change it.
 */
[[gnu::pure]]
int
Rate(const AvailableFile &file) noexcept
{
  int value = 0;

  if (file.type == FileType::MAP) {
    if (Contains(file, "_FULL"))
      value += 4;
    if (!Contains(file, "_HighRes"))
      value += 2;
  } else {
    if (Contains(file, "National"))
      value += 4;
    if (!Contains(file, "OpenAIP"))
      value += 2;
  }

  return value;
}

class RegionFilesWidget final : public RowFormWidget {
  const std::vector<const AvailableFile *> maps, waypoints, airspaces;

  static constexpr unsigned MAP_ROW = 1;

  /** The first row of each list; the rows follow each other. */
  unsigned waypoint_row, airspace_row;

public:
  RegionFilesWidget(const DialogLook &look,
                    std::vector<const AvailableFile *> &&_maps,
                    std::vector<const AvailableFile *> &&_waypoints,
                    std::vector<const AvailableFile *> &&_airspaces) noexcept
    :RowFormWidget(look), maps(std::move(_maps)),
     waypoints(std::move(_waypoints)), airspaces(std::move(_airspaces)) {}

  std::vector<const AvailableFile *> GetSelection() const {
    std::vector<const AvailableFile *> result;

    if (!maps.empty())
      if (const unsigned i = GetValueEnum(MAP_ROW); i < maps.size())
        result.push_back(maps[i]);

    for (unsigned i = 0; i < waypoints.size(); ++i)
      if (GetValueBoolean(waypoint_row + i))
        result.push_back(waypoints[i]);

    for (unsigned i = 0; i < airspaces.size(); ++i)
      if (GetValueBoolean(airspace_row + i))
        result.push_back(airspaces[i]);

    return result;
  }

  /* virtual methods from class Widget */
  void Prepare(ContainerWindow &parent, const PixelRect &rc) noexcept override {
    RowFormWidget::Prepare(parent, rc);

    AddMultiLine(_("These files will be installed. You can change them later in Settings, Site Files."));

    if (maps.empty())
      AddReadOnly(_("Map"), nullptr, _("None for this country"));
    else {
      auto *df = new DataFieldEnum(nullptr);
      for (unsigned i = 0; i < maps.size(); ++i)
        df->addEnumText(MakeLabel(*maps[i]).c_str(), i);
      df->addEnumText(_("None"), maps.size());
      df->SetValue(0U);
      Add(_("Map"), _("Terrain, roads, rivers and towns."), df);
    }

    waypoint_row = AddList(_("Fields and waypoints"), waypoints);
    airspace_row = AddList(_("Airspace"), airspaces);
  }

private:
  unsigned AddList(const char *title,
                   const std::vector<const AvailableFile *> &files) noexcept {
    AddSpacer();
    AddReadOnly(title, nullptr,
                files.empty() ? _("None for this country") : "");

    /* the spacer and the title */
    const unsigned first = n_rows += 2;
    for (unsigned i = 0; i < files.size(); ++i)
      AddBoolean(MakeLabel(*files[i]).c_str(), files[i]->GetName(), i == 0);
    n_rows += files.size();
    return first;
  }

  /** The number of rows so far; starts after message and map. */
  unsigned n_rows = 2;
};

/**
 * All files of one type for the country, the proposed one first.
 */
std::vector<const AvailableFile *>
FindFiles(const FileRepository &repository, const Country &country,
          FileType type)
{
  std::vector<const AvailableFile *> files;
  for (const auto &file : repository)
    if (file.type == type && IsRegionFile(file) &&
        StringIsEqualIgnoreCase(file.GetArea(), country.code.c_str()))
      files.push_back(&file);

  std::stable_sort(files.begin(), files.end(),
                   [](const AvailableFile *a, const AvailableFile *b){
                     return Rate(*a) > Rate(*b);
                   });

  if (type == FileType::MAP)
    /* maps of more than one country, such as the Alps */
    for (const auto &file : repository)
      if (file.type == type && IsRegionFile(file) && file.area.empty())
        files.push_back(&file);

  return files;
}

/**
 * @return nullptr if the pilot cancelled the download; throws on error
 */
AllocatedPath
Download(const AvailableFile &file)
{
  const auto relative = GetFileDownloadRelativePath(file);
  if (relative == nullptr)
    return nullptr;

  if (const auto parent = LocalPath(relative).GetParent(); parent != nullptr)
    Directory::CreateRecursive(parent);

  return DownloadFileModal(_("Download"), file.GetURI(), relative.c_str());
}

void
AppendToList(std::string_view key, const std::vector<AllocatedPath> &paths)
{
  std::string value;
  for (const auto &path : paths) {
    const auto contracted = ContractLocalPath(path);
    if (!value.empty())
      value += '|';
    value += contracted != nullptr ? contracted.c_str() : path.c_str();
  }

  if (!value.empty())
    Profile::Set(key, value.c_str());
}

} // namespace

RegionFiles
ShowRegionDialog(bool &later)
{
  RegionFiles result;
  later = false;

  try {
    DownloadMainRepositoryModal();
  } catch (...) {
    /* an older list is good enough; without any, the message below
       says what to do */
    LogError(std::current_exception());
  }

  FileRepository repository;
  LoadAllRepositories(repository);

  const auto countries = FindCountries(repository);
  if (countries.empty()) {
    ShowMessageBox(_("The list of files could not be downloaded. Connect to the internet and choose your region in Settings, Site Files."),
                   _("Your region"), MB_OK | MB_ICONINFORMATION);
    return result;
  }

  const DialogLook &look = UIGlobals::GetDialogLook();

  /* Translators: the ISO code of the country where most of the readers
     of this language fly */
  const char *const default_country = C_("Region", "US");
  unsigned cursor = 0;
  for (unsigned i = 0; i < countries.size(); ++i)
    if (StringIsEqualIgnoreCase(countries[i].code.c_str(), default_country))
      cursor = i;

  while (true) {
    TextRowRenderer row_renderer;
    auto item_renderer =
      MakeListItemRenderer([&](Canvas &canvas, const PixelRect rc,
                               unsigned idx){
        row_renderer.DrawTextRow(canvas, rc, countries[idx].name);
      });

    const int i = ListPicker(_("Where do you fly?"), countries.size(), cursor,
                             row_renderer.CalculateLayout(*look.list.font_bold),
                             item_renderer);
    if (i < 0 || unsigned(i) >= countries.size()) {
      later = true;
      return result;
    }

    cursor = i;
    const Country &country = countries[i];

    TWidgetDialog<RegionFilesWidget>
      dialog(WidgetDialog::Full{}, UIGlobals::GetMainWindow(), look,
             country.name);
    dialog.AddButton(_("Install"), mrOK);
    dialog.AddButton(_("Back"), mrCancel);
    dialog.SetWidget(look, FindFiles(repository, country, FileType::MAP),
                     FindFiles(repository, country, FileType::WAYPOINT),
                     FindFiles(repository, country, FileType::AIRSPACE));
    if (dialog.ShowModal() != mrOK)
      continue;

    if (dialog.GetWidget().GetSelection().empty()) {
      /* the pilot wants no files: do not ask again at each start */
      later = true;
      return result;
    }

    bool failed = false;
    for (const auto *file : dialog.GetWidget().GetSelection()) {
      AllocatedPath path = nullptr;

      try {
        path = Download(*file);
        if (path == nullptr)
          /* cancelled: keep what is complete */
          break;
      } catch (...) {
        /* one message for all of them, below; the technical reason
           is in the log file */
        LogError(std::current_exception(), file->GetName());
        failed = true;
        continue;
      }

      switch (file->type) {
      case FileType::MAP:
        result.map = std::move(path);
        break;

      case FileType::WAYPOINT:
        result.waypoints.push_back(std::move(path));
        break;

      default:
        result.airspaces.push_back(std::move(path));
        break;
      }
    }

    if (failed)
      ShowMessageBox(_("Some files could not be downloaded. Please check your internet connection."),
                     _("Your region"), MB_OK | MB_ICONEXCLAMATION);

    return result;
  }
}

[[gnu::pure]]
static bool
HasValue(std::string_view key) noexcept
{
  const char *value = Profile::Get(key);
  return value != nullptr && *value != '\0';
}

bool
ShowFirstRegionDialog()
{
  bool asked = false;
  Profile::Get(ProfileKeys::RegionAsked, asked);
  if (asked || HasValue(ProfileKeys::MapFile) ||
      HasValue(ProfileKeys::WaypointFileList) ||
      HasValue(ProfileKeys::AirspaceFileList) ||
      !Net::DownloadManager::IsAvailable())
    return false;

  bool later;
  const auto files = ShowRegionDialog(later);

  if (!later && files.empty())
    /* no internet: ask again next time */
    return false;

  if (files.map != nullptr)
    Profile::SetPath(ProfileKeys::MapFile, files.map);
  AppendToList(ProfileKeys::WaypointFileList, files.waypoints);
  AppendToList(ProfileKeys::AirspaceFileList, files.airspaces);
  Profile::Set(ProfileKeys::RegionAsked, true);
  Profile::Save();

  return files.map != nullptr;
}

#endif
