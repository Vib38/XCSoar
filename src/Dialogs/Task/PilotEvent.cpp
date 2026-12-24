// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#include "PilotEvent.hpp"
#include "Dialogs/Message.hpp"
#include "BackendComponents.hpp"
#include "Components.hpp"
#include "Engine/Task/Ordered/Settings.hpp"
#include "Input/InputEvents.hpp"
#include "Interface.hpp"
#include "Language/Language.hpp"
#include "Task/ProtectedTaskManager.hpp"
#include "time/PeriodClock.hpp"

/** the time of the last event */
static TimeStamp last_event_time = TimeStamp::Undefined();

/** swallows the second tap of a nervous finger: the task engine needs
    a moment until it reports the new start window */
static PeriodClock last_event_clock;

/** the time from @p from until @p to; both are times of day */
static constexpr unsigned
SecondsUntil(FineTime from, FineTime to) noexcept
{
  constexpr int DAY = 24 * 60 * 60;
  const int delta = (to - from).count();
  return unsigned((delta % DAY + DAY) % DAY);
}

PilotEventStatus
GetPilotEventStatus() noexcept
{
  using State = PilotEventStatus::State;

  const NMEAInfo &basic = CommonInterface::Basic();
  const DerivedInfo &calculated = CommonInterface::Calculated();
  const CommonStats &common_stats = calculated.common_stats;

  if (!backend_components || !backend_components->protected_task_manager ||
      !basic.time_available || !calculated.flight.flying ||
      !calculated.ordered_task_stats.task_valid ||
      calculated.ordered_task_stats.start.HasStarted() ||
      common_stats.ordered_summary.active != 0)
    return {};

  const StartConstraints start = backend_components->protected_task_manager
    ->GetOrderedTaskSettings().start_constraints;
  if (start.fai_finish ||
      (start.pev_start_wait_time.count() == 0 &&
       start.pev_start_window.count() == 0))
    return {};

  const TimeSpan &span = common_stats.pev_start_time_span;
  const FineTime now{basic.time};
  if (!span.IsDefined() || span.HasEnded(now))
    /* a window that was missed can be requested again */
    return {State::READY};

  if (!span.HasBegun(now))
    return {State::WAITING, true, SecondsUntil(now, span.GetStart())};

  if (!span.GetEnd().IsValid())
    return {State::OPEN};

  return {State::OPEN, true, SecondsUntil(now, span.GetEnd())};
}

bool
AnnouncePilotEvent() noexcept
{
  if (!CommonInterface::Basic().time_available) {
    ShowMessageBox(_("The time is not known yet: waiting for the GPS."),
                   _("Pilot event (PEV)"), MB_OK | MB_ICONINFORMATION);
    return false;
  }

  if (last_event_clock.IsDefined() &&
      !last_event_clock.Check(std::chrono::seconds{3}))
    return false;

  if (GetPilotEventStatus().IsRunning() &&
      ShowMessageBox(_("The start window is already running. "
                       "Announce a new pilot event and restart it?"),
                     _("Pilot event (PEV)"),
                     MB_YESNO | MB_ICONQUESTION) != IDYES)
    return false;

  last_event_clock.Update();
  last_event_time = CommonInterface::Basic().time;

  /* the same three events as in default.xci */
  InputEvents::eventStatusMessage("Pilot event announced");
  InputEvents::eventLogger("note PEV");
  InputEvents::eventPilotEvent("");
  return true;
}

TimeStamp
GetLastPilotEventTime() noexcept
{
  return last_event_time;
}
