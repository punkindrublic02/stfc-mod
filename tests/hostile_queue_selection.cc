#include "features/hostile_queue_logic.h"
#include <iostream>
#include <limits>
#include <stdexcept>

static int checks = 0;
void       Check(bool value, const char* message)
{
  ++checks;
  if (!value)
    throw std::runtime_error(message);
}

int main()
{
  try {
    using namespace hostile_queue;
    Check(!CancelForInput(false, false), "ordinary left clicks are not cancellation inputs");
    Check(CancelForInput(true, false), "Escape cancels remaining additions");
    Check(CancelForInput(false, true), "right click cancels remaining additions");
    Check(CancelForInput(true, true), "combined cancellation input cancels");
    Check(!IsSelectionGesture(true, false, false, true), "plain T-click must not queue");
    Check(IsSelectionGesture(true, true, false, true), "left Ctrl-T-click");
    Check(IsSelectionGesture(true, false, true, true), "right Ctrl-T-click");
    Check(!IsSelectionGesture(true, true, false, false), "Ctrl-T without click must not queue");
    Check(!IsSelectionGesture(false, true, false, true), "Ctrl-click without T must not queue");
    MouseGesture mouse;
    Check(!mouse.Update(true, false, true, true, 10, 20), "mouse down only arms selection");
    Check(mouse.Update(false, true, true, true, 12, 21), "left release selects at pointer");
    Check(!mouse.Update(false, true, true, true, 12, 21), "release cannot refill");
    Check(!mouse.Update(false, true, true, true, 10, 20), "release without press ignored");
    mouse.Update(true, false, true, true, 10, 20);
    Check(!mouse.Update(false, true, true, true, 30, 20), "drag is not a click");
    mouse.Update(true, false, true, true, 10, 20);
    mouse.Update(false, false, true, true, 30, 20);
    Check(!mouse.Update(false, true, true, true, 10, 20), "drag return still cancelled");
    mouse.Update(true, false, true, true, 10, 20);
    Check(!mouse.Update(false, true, true, false, 10, 20), "UI release ignored");
    mouse.Update(true, false, true, false, 10, 20);
    Check(!mouse.Update(false, true, true, true, 10, 20), "UI press cannot select world");
    mouse.Update(true, false, true, true, 10, 20);
    Check(!mouse.Update(false, true, false, true, 10, 20), "released chord cancels click");
    ClickSelection request;
    Check(!request.Take(123, true), "ordinary selection cannot queue");
    request.Begin();
    Check(request.Take(123, true), "explicit hit-test can select a fleet");
    Check(!request.Take(124, true), "one target per explicit click");
    request.Begin();
    Check(!request.Take(123, false), "nonfleet POI ignored");
    Check(!request.Take(124, true), "nonfleet click cannot fall back to previous fleet");
    request.Begin();
    request.End();
    Check(!request.Take(123, true), "delayed unrelated selection ignored");
    request.Begin();
    Check(!request.Take(0, true), "empty hit-test ignored");
    PendingSelection pending;
    pending.Start(900000000000000001LL, 20, 1000);
    Check(pending.Active(), "click waits for its own preview");
    Check(pending.IsCurrent(20, 2499), "preview can arrive on a later frame");
    Check(pending.Take() == 900000000000000001LL, "pending target retains full-width ID");
    Check(!pending.Active() && pending.Take() == 0, "preview consumed once, never refill");
    pending.Start(10, 20, 1000);
    Check(!pending.IsCurrent(21, 1001) && !pending.Active(), "ship change cancels pending click");
    pending.Start(10, 20, 1000);
    Check(!pending.IsCurrent(20, 2500) && !pending.Active(), "preview deadline expires");
    pending.Start(10, 20, 1000);
    pending.Cancel();
    Check(!pending.Active(), "new click or screen change cancels pending request");
    pending.Start(10, 20, 1000);
    pending.Start(11, 21, 2000);
    Check(pending.target == 11 && pending.IsCurrent(21, 2001), "latest click replaces previous request");
    pending.Start(0, 20, 1000);
    Check(!pending.Active(), "invalid pending target rejected");
    pending.Start(10, 0, 1000);
    Check(!pending.Active(), "missing selected ship rejected");
    Target clicked{900000000000000001LL, 42, 1, 100, 40, 0, 0, 0, 0, true};
    auto   near = clicked;
    near.id += 1;
    near.x   = 1;
    auto far = clicked;
    far.id += 2;
    far.x       = 3;
    auto middle = clicked;
    middle.id += 3;
    middle.x = 2;
    std::vector<Target> many;
    for (int i = 1; i < 20; ++i) {
      auto target = clicked;
      target.id += i;
      target.x = i;
      many.push_back(target);
    }
    Check(Select(clicked, many, 9, 0).size() == 9, "selected ship nine-slot capacity");
    {
      PacedBatch nine;
      Check(nine.Start(20, clicked, Select(clicked, many, 9, 0), 9, 0, 1000), "nine-target input regression starts");
      for (int i = 0; i < 9; ++i) {
        // Ordinary left clicks do not enter the explicit cancellation policy.
        if (CancelForInput(false, false))
          nine.Cancel();
        const auto now = 1000 + (i + 1) * PacedBatch::IntervalMs;
        Check(nine.Tick(now) == BatchTick::kReady, "ordinary clicks allow each of nine paced additions");
        nine.Confirm(now);
      }
      Check(!nine.Active() && nine.cursor == 9, "nine-target batch finishes without a two-target stop");
    }
    Check(Select(clicked, many, 3, 0).size() == 3, "switching to lower-capacity ship respects its limit");
    PacedBatch batch;
    Check(batch.Start(20, clicked, {clicked.id, near.id, far.id}, 3, 0, 1000), "finite paced batch starts");
    Check(batch.Tick(1000) == BatchTick::kWaiting, "first addition waits instead of bursting after preview");
    Check(batch.Tick(1749) == BatchTick::kWaiting, "minimum gap enforced");
    Check(batch.Tick(1750) == BatchTick::kReady && batch.Next() == clicked.id, "clicked target first at due time");
    batch.Confirm(1750);
    Check(batch.Tick(2000) == BatchTick::kWaiting, "cannot add another target in same interval");
    Check(batch.Tick(2500) == BatchTick::kReady && batch.Next() == near.id, "second fixed target at next interval");
    batch.Confirm(2700);
    Check(batch.Tick(3449) == BatchTick::kWaiting, "late frames do not cause catch-up bursts");
    Check(batch.Tick(3450) == BatchTick::kReady, "late confirmation starts a fresh full interval");
    batch.Confirm(3450);
    Check(!batch.Active() && batch.Tick(5000) == BatchTick::kInactive, "completed batch never refills");
    Check(!batch.Start(20, clicked, {clicked.id, near.id}, 2, 1, 6000), "cannot exceed original remaining slots");
    Check(batch.Start(20, clicked, {clicked.id}, 2, 1, 6000), "new explicit gesture may start another batch");
    Check(!batch.Start(20, clicked, {near.id}, 3, 0, 6001), "overlapping batches refused");
    batch.Cancel();
    Check(!batch.Active() && batch.Next() == 0, "queue clear or rejection cancels remaining targets");
    batch.Start(20, clicked, {clicked.id}, 3, 0, 7000);
    Check(batch.Tick(9001) == BatchTick::kExpired && !batch.Active(), "long frame gap cancels instead of replaying");
    batch.Start(20, clicked, {clicked.id}, 3, 0, 10000);
    Check(batch.Tick(9999) == BatchTick::kExpired, "clock regression cancels");
    batch.Start(20, clicked, {clicked.id}, 3, 0, 11000);
    batch.Tick(12000);
    batch.Tick(13000);
    batch.Tick(14000);
    Check(batch.Tick(14750) == BatchTick::kExpired, "uncompleted batch has a finite deadline");
    Check(Select(clicked, {far, near, middle}, 3, 0) == std::vector<int64_t>{clicked.id, near.id, middle.id},
          "clicked first, nearest next, full-width IDs");
    Check(Select(clicked, {far, near, middle}, 3, 2) == std::vector<int64_t>{clicked.id}, "existing queue preserved");
    Check(Select(clicked, {near}, 1, 0).size() == 1, "single slot");
    Check(Select(clicked, {near}, 3, 3).empty(), "full queue");
    Check(Select(clicked, {near}, 0, 0).empty(), "locked capacity");
    Check(Select(clicked, {near}, 3, -1).empty(), "unreadable count");
    Check(Select(clicked, {clicked, near, near}, 5, 0).size() == 2, "deduplicate");
    auto other = near;
    other.level++;
    Check(Select(clicked, {other}, 5, 0).size() == 1, "level mismatch");
    other = near;
    other.hull++;
    Check(Select(clicked, {other}, 5, 0).size() == 1, "hull mismatch");
    other = near;
    other.system++;
    Check(Select(clicked, {other}, 5, 0).size() == 1, "system mismatch");
    other = near;
    other.galaxy++;
    Check(Select(clicked, {other}, 5, 0).size() == 1, "galaxy mismatch");
    other = near;
    other.instance++;
    Check(Select(clicked, {other}, 5, 0).size() == 1, "instance mismatch");
    other          = near;
    other.eligible = false;
    Check(Select(clicked, {other}, 5, 0).size() == 1, "ineligible candidate");
    other   = near;
    other.x = std::numeric_limits<double>::quiet_NaN();
    Check(Select(clicked, {other}, 5, 0).size() == 1, "invalid coordinates");
    other    = near;
    other.id = 0;
    Check(Select(clicked, {other}, 5, 0).size() == 1, "missing ID");
    other   = near;
    other.x = -1;
    Check(Select(clicked, {other, near}, 5, 0)[1] == near.id, "stable distance ties");
    clicked.eligible = false;
    Check(Select(clicked, {near}, 5, 0).empty(), "invalid click cannot select neighbors");
    std::cout << "Hostile queue selection tests passed (" << checks << " checks)\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
