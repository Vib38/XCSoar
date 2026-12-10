// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

class OrderedTask;

bool
OrderedTaskSave(OrderedTask &task);

/**
 * Save @p task in the task directory as "NAME.tsk", and give it that
 * name.
 */
void
OrderedTaskSave(OrderedTask &task, const char *name);

/**
 * Make @p task the active task, and save it as the default task, like
 * the task manager does when it closes.  The caller has checked the
 * task.
 *
 * Throws if the default task cannot be saved.
 */
void
CommitOrderedTask(OrderedTask &task);

/**
 * Send @p task to the connected loggers, after checking it.
 */
void
DeclareOrderedTask(const OrderedTask &task) noexcept;

/**
 * Fly @p task the other way round: swap the start and the finish
 * (keeping their zones) and reverse the turn points.
 */
void
ReverseOrderedTask(OrderedTask &task) noexcept;
