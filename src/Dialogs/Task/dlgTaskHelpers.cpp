// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "dlgTaskHelpers.hpp"
#include "Dialogs/Error.hpp"
#include "Dialogs/Message.hpp"
#include "Dialogs/TextEntry.hpp"
#include "Language/Language.hpp"
#include "Task/SaveFile.hpp"
#include "Engine/Task/Ordered/OrderedTask.hpp"
#include "LocalPath.hpp"
#include "Repository/FileType.hpp"
#include "system/FileUtil.hpp"
#include "system/Path.hpp"
#include "util/StaticString.hxx"

#include <cstring>
#include <string_view>

static AllocatedPath
GetTaskPath(const std::string &name) noexcept
{
  return AllocatedPath::Build(MakeLocalPath(GetFileTypeDefaultDir(FileType::TASK).c_str()),
                              name.c_str());
}

std::string
AskTaskFileName(const char *initial, Path current) noexcept
{
  StaticString<64> value(initial);

  while (true) {
    if (!TextEntryDialog(value, _("Enter a task name")))
      return {};

    std::string name;
    for (const char *i = value.c_str(); *i != 0; ++i)
      /* these are not allowed in the name of a file */
      name.push_back(strchr("/\\:*?\"<>|", *i) != nullptr ? '-' : *i);

    while (!name.empty() && name.front() == ' ')
      name.erase(name.begin());
    while (!name.empty() && name.back() == ' ')
      name.pop_back();

    if (name.empty()) {
      /* the file would be hidden */
      ShowMessageBox(_("Please enter a name."), _("Task not saved"),
                     MB_OK | MB_ICONEXCLAMATION);
      continue;
    }

    name += ".tsk";

    const auto path = GetTaskPath(name);
    if (File::Exists(path) && (current == nullptr || path != current)) {
      StaticString<256> text;
      text.Format(_("'%s' already exists. Overwrite?"),
                  GetTaskDisplayName(name.c_str()).c_str());
      if (ShowMessageBox(text, _("Overwrite"),
                         MB_YESNO | MB_ICONQUESTION) != IDYES)
        continue;
    }

    return name;
  }
}

std::string
GetTaskDisplayName(const char *_name) noexcept
{
  std::string_view name{_name};
  if (name == "Default.tsk")
    return _("Current task");

  if (name.ends_with(".tsk"))
    name.remove_suffix(4);

  return std::string{name};
}

bool
OrderedTaskSave(OrderedTask &task)
{
  const auto name = AskTaskFileName("", nullptr);
  if (name.empty())
    return false;

  try {
    SaveTask(GetTaskPath(name), task);
  } catch (...) {
    ShowError(std::current_exception(), _("Failed to save file."));
    return false;
  }

  task.SetName(name.c_str());
  return true;
}
