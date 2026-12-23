// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

struct Plane;
namespace PolarStore { struct Item; }

void
dlgPlanesShowModal() noexcept;

bool
dlgPlaneDetailsShowModal(Plane &plane) noexcept;

bool
dlgPlanePolarShowModal(Plane &plane) noexcept;

/**
 * Copy the polar and the masses of a built-in glider type.
 */
void
ApplyPolar(Plane &plane, const PolarStore::Item &item) noexcept;
