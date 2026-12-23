// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include <string>

class OrderedTask;
class Path;

bool
OrderedTaskSave(OrderedTask &task);

/**
 * Ask the user for the name of a task file.
 *
 * @param name the initial value, without suffix
 * @param current the file which may be overwritten without asking, or
 * nullptr
 * @return a valid file name with suffix, or an empty string if there
 * is nothing to do
 */
std::string
AskTaskFileName(const char *name, Path current) noexcept;

/**
 * The name of a task file for the screen: without the usual suffix,
 * and with a proper name for the file XCSoar saves automatically.
 */
std::string
GetTaskDisplayName(const char *name) noexcept;
