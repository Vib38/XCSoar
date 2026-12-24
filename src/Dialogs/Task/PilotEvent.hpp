// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "time/Stamp.hpp"

#include <cstdint>

struct PilotEventStatus {
  enum class State : uint8_t {
    /** the task has no start window that depends on a pilot event, or
        the task was already started */
    UNUSED,

    /** the start window can be requested */
    READY,

    /** the start will open in #seconds */
    WAITING,

    /** the start is open, for #seconds more (if #has_countdown) */
    OPEN,
  };

  State state = State::UNUSED;
  bool has_countdown = false;
  unsigned seconds = 0;

  constexpr bool operator==(const PilotEventStatus &) const noexcept = default;

  /** would another pilot event move a start window in progress? */
  constexpr bool IsRunning() const noexcept {
    return state == State::WAITING || state == State::OPEN;
  }
};

/**
 * Where is the start window that was requested by the last pilot
 * event (PEV)?  This only reads what was calculated by the task
 * engine.
 */
[[gnu::pure]]
PilotEventStatus
GetPilotEventStatus() noexcept;

/**
 * Announce a pilot event, exactly like the "9" key does.  Asks for
 * confirmation if a start window is already in progress.
 *
 * @return true if the event was announced
 */
bool
AnnouncePilotEvent() noexcept;

/**
 * The (UTC) time of the last event announced by AnnouncePilotEvent(),
 * or undefined.
 */
[[gnu::pure]]
TimeStamp
GetLastPilotEventTime() noexcept;
