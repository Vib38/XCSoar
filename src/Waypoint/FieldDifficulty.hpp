// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Engine/Waypoint/Waypoint.hpp"

#include <cstdint>
#include <string_view>

/**
 * How hard it is to land in a field, according to the tags in the
 * waypoint files of planeur.net ("Guide des aires de sécurité dans les
 * Alpes").
 */
enum class FieldDifficulty : uint8_t {
  /** not rated, or without particular difficulty */
  NONE,

  /** red in the guide: damage is possible */
  DIFFICULT,

  /** black in the guide: last resort, damage is likely */
  VERY_DIFFICULT,
};

[[gnu::pure]]
inline FieldDifficulty
GetFieldDifficulty(const Waypoint &waypoint) noexcept
{
  const std::string_view comment{waypoint.comment};
  if (comment.find("{tres_difficile}") != comment.npos)
    return FieldDifficulty::VERY_DIFFICULT;

  if (comment.find("{difficile}") != comment.npos)
    return FieldDifficulty::DIFFICULT;

  return FieldDifficulty::NONE;
}
