#pragma once
#include <chrono>
#include <cstdint>
#include <ctime>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace nooklet {

// Local wall time, at minute precision. No conversion through UTC at midnight.
using Time = std::chrono::local_time<std::chrono::minutes>;
inline constexpr std::chrono::minutes scheduleLead{30};
inline constexpr auto meetingLead = scheduleLead; // Source compatibility for existing integrations.
using Id = std::int64_t;
enum class Owner { user, ai };
enum class State { todo, doing, done };
enum class Alert { none, yellow, red };

struct Task {
    Id id = 0;
    std::string title;
    Time created{};
    std::optional<Time> due; // Deadline for tasks, start time for schedules.
    std::optional<Time> end; // End time for schedules.
    bool meeting = false;
    bool meetingNotified = false; // Managed by the store, independent of edits.
    Owner owner = Owner::user;
    State state = State::todo;
    std::string progress;
    bool muted = false;
    std::optional<Time> completed;
    std::int64_t revision = 0;
};

struct Reminders {
    bool red = true;
    bool yellow = true;
    int leadMinutes = 30;
    int previousDayMinute = 16 * 60 + 30;
    bool operator==(const Reminders&) const = default;
};

struct Invalid : std::invalid_argument { using invalid_argument::invalid_argument; };
struct Conflict : std::runtime_error { using runtime_error::runtime_error; };
struct Missing : std::runtime_error { using runtime_error::runtime_error; };

Time now();
Time localTime(std::time_t instant);
Time parseTime(std::string_view text);
int parseClock(std::string_view text);
std::string formatTime(Time time);
std::string formatClock(int minute);
Time defaultDue(Time created);
Task draft(Time created);
void validate(const Task& task);
void validate(const Reminders& options);
Alert reminder(const Task& task, const Reminders& options, Time at);
bool scheduleReminder(const Task& task, Time at);
inline bool meetingReminder(const Task& task, Time at) { return scheduleReminder(task, at); }
void finish(Task& task, Time at);
void reopen(Task& task);
const char* name(Owner value);
const char* name(State value);
const char* name(Alert value);
} // namespace nooklet
