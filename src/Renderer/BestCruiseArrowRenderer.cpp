// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "BestCruiseArrowRenderer.hpp"
#include "Screen/Layout.hpp"
#include "ui/dim/BulkPoint.hpp"
#include "util/Macros.hpp"

static constexpr struct {
  int x, y;
} template_arrow[] = {
  { -1, -40 },
  { -1, -62 },
  { -6, -62 },
  {  0, -70 },
  {  6, -62 },
  {  1, -62 },
  {  1, -40 },
};

static_assert(ARRAY_SIZE(template_arrow) == BestCruiseArrowRenderer::arrow_size,
              "template must match arrow_size");

unsigned
BestCruiseArrowRenderer::GetScale() noexcept
{
  return Layout::Scale(100U);
}

void
BestCruiseArrowRenderer::Build(BulkPixelPoint *dest, int y_offset) noexcept
{
  for (unsigned i = 0; i < arrow_size; ++i) {
    dest[i].x = template_arrow[i].x;
    dest[i].y = template_arrow[i].y + y_offset;
  }
}

int
BestCruiseArrowRenderer::YOffsetForRadius(unsigned radius_from_center,
                                          int scale) noexcept
{
  return -center_y - int(radius_from_center * 100 / scale);
}
