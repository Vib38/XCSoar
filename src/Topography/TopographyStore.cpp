// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "Topography/TopographyStore.hpp"
#include "Index.hpp"
#include "util/StringAPI.hxx"
#include "util/StringCompare.hxx"
#include "io/LineReader.hpp"
#include "system/ConvertPathName.hpp"
#include "system/Path.hpp"
#include "Operation/Operation.hpp"
#include "Compatibility/path.h"
#include "LogFile.hpp"

#include <algorithm>
#include <cstdint>
#include <string_view>

#include <windef.h> // for MAX_PATH

/**
 * The colours of XCSoar Lite for the layers of the official map files
 * (mapgen): pale roads and soft water on the pale relief, instead of the
 * yellow, pink and orange in the files.  Other layers keep the look
 * their file asks for.
 */
struct LiteTopographyStyle {
  std::string_view name;
  BGRA8Color color;
  unsigned pen_width;

  /** show the names from this map scale on, or 0 for the file's value */
  double label_range;
};

static constexpr LiteTopographyStyle lite_topography_styles[] = {
  { "city_area", {0xd6, 0xcd, 0xbe, 0x70}, 1, 0 },
  { "water_area", {0x60, 0xa0, 0xd6}, 1, 0 },
  { "water_line", {0x60, 0xa0, 0xd6}, 1, 0 },
  { "roadbig_line", {0xff, 0xff, 0xff}, 3, 0 },
  { "roadmedium_line", {0xfa, 0xfa, 0xfa}, 2, 0 },
  { "roadsmall_line", {0xf1, 0xec, 0xe2}, 1, 0 },
  { "railway_line", {0x94, 0xa3, 0xb8}, 1, 0 },
  { "city_point", {0x47, 0x55, 0x69}, 1, 50000 },
  { "town_point", {0x47, 0x55, 0x69}, 1, 25000 },
  { "airstrip_area", {0xcb, 0xd5, 0xe1}, 1, 0 },
};

static void
ApplyLiteStyle(TopographyIndexEntry &entry) noexcept
{
  for (const auto &style : lite_topography_styles) {
    if (entry.name != style.name)
      continue;

    entry.color = style.color;
    entry.pen_width = style.pen_width;
    if (style.label_range > 0) {
      entry.label_range = std::max(entry.label_range, style.label_range);
      entry.shape_range = std::max(entry.shape_range, style.label_range);
    }
    break;
  }
}

TopographyStore::TopographyStore() noexcept {}
TopographyStore::~TopographyStore() noexcept = default;

double
TopographyStore::GetNextScaleThreshold(double map_scale) const noexcept
{
  double result(-1);
  for (const auto &file : files) {
    double threshold = file.GetNextScaleThreshold(map_scale);
    if (threshold > result)
      result = threshold;
  }

  return result;
}

unsigned
TopographyStore::ScanVisibility(const WindowProjection &m_projection,
                                unsigned max_update) noexcept
{
  // check if any needs to have cache updates because wasnt
  // visible previously when bounds moved

  // we will make sure we update at least one cache per call
  // to make sure eventually everything gets refreshed
  unsigned num_updated = 0;
  for (auto &file : files) {
    try {
      if (file.Update(m_projection)) {
        ++num_updated;
        if (num_updated >= max_update)
          break;
      }
    } catch (...) {
      LogError(std::current_exception());
    }
  }

  serial += num_updated;
  return num_updated;
}

void
TopographyStore::LoadAll() noexcept
{
  for (auto &i : files)
    i.LoadAll();
}

void
TopographyStore::Load(NLineReader &reader,
                      Path directory, struct zzip_dir *zdir) noexcept
{
  Reset();

  // Create buffer for the shape filenames
  // (shape_filename will be modified with the shape_filename_end pointer)
  char shape_filename[MAX_PATH];
  if (directory != nullptr) {
    const NarrowPathName narrow_directory(directory);
    strcpy(shape_filename, narrow_directory);
    strcat(shape_filename, DIR_SEPARATOR_S);
  } else
    shape_filename[0] = 0;

  char *shape_filename_end = shape_filename + strlen(shape_filename);

  // Iterate through shape files in the "topology.tpl" file until
  // end or max. file number reached
  auto i = files.before_begin();
  while (char *line = reader.ReadLine()) {
    // .tpl Line format: filename,range,icon,field,r,g,b,pen_width,label_range,important_range,alpha

    auto entry = ParseTopographyIndexLine(line);
    if (!entry)
      continue;

    ApplyLiteStyle(*entry);

    // Extract filename and append it to the shape_filename buffer
    memcpy(shape_filename_end, entry->name.data(), entry->name.size());
    // Append ".shp" file extension to the shape_filename buffer
    strcpy(shape_filename_end + entry->name.size(), ".shp");

    // Create TopographyFile instance from parsed line
    try {
      i = files.emplace_after(i,
                              zdir, shape_filename,
                              entry->shape_range,
                              entry->label_range,
                              entry->important_label_range,
                              entry->color,
                              entry->shape_field,
                              entry->icon, entry->mdpi_icon,
                              entry->xhdpi_icon, entry->xxhdpi_icon,
                              entry->pen_width);
    } catch (...) {
      LogError(std::current_exception());
    }
  }
}

void
TopographyStore::Reset() noexcept
{
  files.clear();
}
