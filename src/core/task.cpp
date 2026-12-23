#include "core/task.hpp"
#include <charconv>
#include <cstdio>
#include <ctime>

namespace nooklet {
using namespace std::chrono;

namespace {
int digits(std::string_view s) {
    int n = 0;
    const auto result = std::from_chars(s.data(), s.data() + s.size(), n);
    if (result.ec != std::errc{} || result.ptr != s.data() + s.size() || s.front() == '-')
        throw Invalid("日期或时间格式无效");
    return n;
}

void checkTime(Time t) {
    const auto day = floor<days>(t);
    if (day < local_days{year{1601}/1/1} || day >= local_days{year{10000}/1/1})
        throw Invalid("年份需在 1601 至 9999 之间");
}
} // namespace

Time now() {
    return localTime(std::time(nullptr));
}

Time localTime(std::time_t instant) {
    std::tm tm{};
#ifdef _WIN32
    if (localtime_s(&tm, &instant)) throw std::runtime_error("无法读取系统时间");
#else
    if (!localtime_r(&instant, &tm)) throw std::runtime_error("无法读取系统时间");
#endif
    const auto date = year{1900 + tm.tm_year}/(tm.tm_mon + 1)/tm.tm_mday;
    return local_days{date} + hours{tm.tm_hour} + minutes{tm.tm_min};
}

int parseClock(std::string_view s) {
    if (s.size() != 5 || s[2] != ':') throw Invalid("时间格式应为 HH:mm");
    const int h = digits(s.substr(0, 2)), m = digits(s.substr(3, 2));
    if (h > 23 || m > 59) throw Invalid("时间应在 00:00 至 23:59 之间");
    return h * 60 + m;
}

Time parseTime(std::string_view s) {
    if (s.size() != 16 || s[4] != '-' || s[7] != '-' || (s[10] != 'T' && s[10] != ' '))
        throw Invalid("时间格式应为 YYYY-MM-DDTHH:mm");
    const auto date = year{digits(s.substr(0, 4))}/digits(s.substr(5, 2))/digits(s.substr(8, 2));
    if (!date.ok()) throw Invalid("日期不存在");
    auto result = local_days{date} + minutes{parseClock(s.substr(11))};
    checkTime(result);
    return result;
}

std::string formatClock(int minute) {
    if (minute < 0 || minute >= 1440) throw Invalid("时间应在 00:00 至 23:59 之间");
    char buf[8]{};
    std::snprintf(buf, sizeof buf, "%02d:%02d", minute / 60, minute % 60);
    return buf;
}

std::string formatTime(Time time) {
    checkTime(time);
    const auto day = floor<days>(time);
    const year_month_day ymd{day};
    char buf[20]{};
    std::snprintf(buf, sizeof buf, "%04d-%02u-%02uT", int(ymd.year()), unsigned(ymd.month()), unsigned(ymd.day()));
    return buf + formatClock(static_cast<int>((time - day).count()));
}

Time defaultDue(Time created) {
    const auto cutoff = floor<days>(created) + hours{17};
    return cutoff + days{created >= cutoff ? 1 : 0};
}

Task draft(Time created) {
    Task task;
    task.created = created;
    task.due = defaultDue(created);
    return task;
}

void validate(const Task& t) {
    if (t.title.find_first_not_of(" \r\n\t\v\f") == std::string::npos)
        throw Invalid("请填写任务名称");
    if (t.title.size() > 4096 || t.title.find_first_of("\r\n\0", 0, 3) != std::string::npos)
        throw Invalid("任务名称需为单行，最多 4096 个 UTF-8 字节");
    if (t.progress.size() > 16384 || t.progress.find('\0') != std::string::npos)
        throw Invalid("进度说明最多 16384 个 UTF-8 字节");
    if ((t.state == State::done) != t.completed.has_value())
        throw Invalid("任务状态与实际完成时间不符");
    checkTime(t.created);
    if (t.meeting && !t.due) throw Invalid("日程必须设置开始时间");
    if (t.due) checkTime(*t.due);
    if (t.end) checkTime(*t.end);
    if (t.meeting && t.end && *t.end < *t.due) throw Invalid("日程结束时间不能早于开始时间");
    if (!t.meeting && t.end) throw Invalid("普通任务不能设置结束时间");
    if (t.completed) checkTime(*t.completed);
}

void validate(const Reminders& opts) {
    if (opts.leadMinutes < 0 || opts.leadMinutes > 1440)
        throw Invalid("提前量需在 0 到 1440 分钟之间");
    if (opts.previousDayMinute < 0 || opts.previousDayMinute >= 1440)
        throw Invalid("前一天的提醒时间无效");
}

Alert reminder(const Task& task, const Reminders& opts, Time at) {
    if (!task.due || task.muted || task.state == State::done) return Alert::none;
    if (opts.red && at >= *task.due - minutes{opts.leadMinutes}) return Alert::red;

    // Tasks first created on the due date skip the previous-day reminder.
    const auto dueDay = floor<days>(*task.due);
    const auto yellowAt = dueDay - days{1} + minutes{opts.previousDayMinute};
    if (opts.yellow && task.created < dueDay && at >= yellowAt && at < *task.due)
        return Alert::yellow;
    return Alert::none;
}

bool scheduleReminder(const Task& task, Time at) {
    return task.meeting && task.due && !task.meetingNotified && !task.muted && task.state != State::done &&
           at >= *task.due - meetingLead && at < *task.due;
}

void finish(Task& t, Time at) {
    if (t.state == State::done) return;
    t.completed = at;
    t.state = State::done;
}

void reopen(Task& t) {
    if (t.state != State::done) return;
    t.state = State::todo;
    t.completed.reset();
}

const char* name(Owner v) { return v == Owner::ai ? "ai" : "user"; }
const char* name(State v) {
    if (v == State::doing) return "doing";
    return v == State::done ? "done" : "todo";
}
const char* name(Alert v) {
    if (v == Alert::red) return "red";
    return v == Alert::yellow ? "yellow" : "none";
}
} // namespace nooklet
