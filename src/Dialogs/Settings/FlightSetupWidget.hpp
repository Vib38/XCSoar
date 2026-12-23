// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include <memory>

class Widget;

/**
 * The rows of the "Flight Setup" dialog, to be shown on another page.
 */
std::unique_ptr<Widget>
CreateFlightSetupWidget();
