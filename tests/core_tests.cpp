#include "check.hpp"
#include "core/task.hpp"
#include <iostream>

using namespace nooklet;
using namespace std::chrono;

int main() try {
    for (auto bad : {"2026-02-29T00:00", "2024-13-10T12:00", "2025-01-01 24:00",
                     "2020-04-31T09:00", "2023-11-30T23:60", "2020-00-11T-0:10",
                     "2023-01-01T01:01Z", "2023-11-11 1:2", "0000-01-01T00:00"})
        throws<Invalid>([&] { parseTime(bad); });
    auto t = parseTime("2024-02-28 17:00");
    CHECK(formatTime(defaultDue(t - minutes{1})) == "2024-02-28T17:00");
    CHECK(formatTime(defaultDue(t)) == "2024-02-29T17:00");
    CHECK(formatTime(defaultDue(parseTime("2026-12-31T23:59"))) == "2027-01-01T17:00");
    Task a = draft(t);
    throws<Invalid>([&] { validate(a); });
    a.title = "季度报告";
    CHECK(a.owner == Owner::user && a.state == State::todo && !a.muted);
    validate(a);
    a.meeting = true;
    a.end = *a.due + hours{1};
    validate(a);
    a.end = *a.due - minutes{1};
    throws<Invalid>([&] { validate(a); });
    a.end.reset();
    validate(a);
    a.meeting = false;
    Reminders r;
    CHECK(reminder(a, r, t) == Alert::yellow);
    a.created -= days{1};
    CHECK(reminder(a, r, t - minutes{31}) == Alert::none);
    CHECK(reminder(a, r, t - minutes{30}) == Alert::yellow);
    CHECK(reminder(a, r, t + hours{15}) == Alert::yellow);
    CHECK(reminder(a, r, *a.due - minutes{31}) == Alert::yellow);
    CHECK(reminder(a, r, *a.due - minutes{30}) == Alert::red);
    CHECK(reminder(a, r, *a.due + days{2}) == Alert::red);
    a.muted = true;
    CHECK(reminder(a, r, *a.due) == Alert::none);
    a.muted = false;
    r.red = false;
    CHECK(reminder(a, r, *a.due - minutes{1}) == Alert::yellow);
    CHECK(reminder(a, r, *a.due) == Alert::none);
    r.yellow = false;
    CHECK(reminder(a, r, t) == Alert::none);
    r = {true, true, 45, 18 * 60};
    CHECK(reminder(a, r, t) == Alert::none);
    CHECK(reminder(a, r, t + hours{1}) == Alert::yellow);
    a.due = parseTime("2024-02-29T00:15");
    CHECK(reminder(a, r, parseTime("2024-02-28T23:30")) == Alert::red);
    const auto notifyAt = parseTime("2024-02-28T23:45");
    CHECK(!scheduleReminder(a,notifyAt));
    a.meeting = true;
    CHECK(!scheduleReminder(a,notifyAt-minutes{1}));
    CHECK(scheduleReminder(a,notifyAt));
    CHECK(scheduleReminder(a,*a.due-minutes{1}));
    CHECK(!scheduleReminder(a,*a.due));
    CHECK(!scheduleReminder(a,*a.due+days{1}));
    a.meetingNotified = true;
    CHECK(!scheduleReminder(a,notifyAt));
    CHECK(reminder(a,r,notifyAt) == Alert::red);
    a.meetingNotified = false;
    a.muted = true;
    CHECK(!scheduleReminder(a,notifyAt));
    a.muted = false;
    finish(a,notifyAt);
    CHECK(!scheduleReminder(a,notifyAt));
    reopen(a);
    a.due.reset();
    throws<Invalid>([&] { validate(a); });
    a = draft(t - hours{1});
    a.title = "当天";
    CHECK(reminder(a, {}, t - minutes{31}) == Alert::none);
    CHECK(reminder(a, {}, t - minutes{30}) == Alert::red);
    a.state = State::doing;
    finish(a, t);
    finish(a, t + minutes{3});
    CHECK(a.completed == t && reminder(a, {}, t) == Alert::none);
    reopen(a);
    CHECK(!a.completed && a.state == State::todo);
    a.due.reset();
    CHECK(reminder(a, {}, t + days{9}) == Alert::none);
    throws<Invalid>([] { validate(Reminders{true, true, -1, 0}); });
    throws<Invalid>([] { validate(Reminders{true, true, 0, 1440}); });
    CHECK(parseTime(formatTime(t)) == t);
    std::cout << "Core time and task checks passed.\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
