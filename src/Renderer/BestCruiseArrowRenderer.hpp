// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct BulkPixelPoint;

namespace BestCruiseArrowRenderer
{
  static constexpr unsigned arrow_size = 7;
  static constexpr int center_y = -55;

  [[nodiscard]] unsigned GetScale() noexcept;

  void Build(BulkPixelPoint *dest, int y_offset=0) noexcept;

  [[nodiscard]] int YOffsetForRadius(unsigned radius_from_center,
                                     int scale) noexcept;
}
