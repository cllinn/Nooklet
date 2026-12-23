#include "storage/store.hpp"
#include "check.hpp"
#include <filesystem>
#include <iostream>

using namespace nooklet;
namespace fs = std::filesystem;

int main() try {
    const auto path = "nooklet-store-test-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()) + ".sqlite3";
    {
        Store a(path), b(path);
        CHECK(a.list().empty());
        const auto v = b.dataVersion();
        auto t = draft(parseTime("2026-12-14T16:50"));
        t.title = "报告 '🚀' ; UPDATE tasks --";
        t.owner = Owner::ai;
        t = a.put(t);
        CHECK(t.id > 0 && t.revision == 1);
        CHECK(b.dataVersion() != v);
        auto stale = b.get(t.id);
        CHECK(stale.title == t.title && stale.owner == Owner::ai && stale.created == t.created);
        t.state = State::doing;
        t.progress = "第一步\n第二步";
        t = a.put(t);
        CHECK(t.revision == 2);
        throws<Conflict>([&] { b.put(stale); });
        CHECK(b.get(t.id).progress == t.progress);
        auto later = t;
        later.id = 0;
        later.due.reset();
        later.muted = true;
        later = b.put(later);
        auto earlier = t;
        earlier.id = 0;
        earlier.due = t.created;
        earlier = b.put(earlier);
        auto active = a.list();
        CHECK(active.size() == 3 && active.front().id == earlier.id && active.back().muted);
        finish(t, t.created);
        t = a.put(t);
        CHECK(b.list().size() == 2 && b.list(View::all).size() == 3);
        CHECK(b.list(View::archive).at(0).completed == t.completed);
        reopen(t);
        a.put(t);
        CHECK(b.list(View::archive).empty() && b.list().size() == 3);
        throws<Missing>([&] { b.get(99); });
        const Reminders changed{false, true, 45, 970};
        CHECK(a.reminders() == Reminders{});
        a.setReminders(changed, {});
        CHECK(b.reminders() == changed);
        throws<Conflict>([&] { b.setReminders({}, {}); });
        throws<Invalid>([&] { a.setReminders({true, false, -1, 900}, changed); });
        b.saveWindowState("-301 120 400 500");
        CHECK(a.windowState() == "-301 120 400 500");
    }
    {
        Store reopened(path);
        CHECK(reopened.list().size() == 3);
        auto task = draft(parseTime("2026-12-14T16:50"));
        task.title = "邮件任务";
        auto invalid = task;
        invalid.title.clear();
        throws<Invalid>([&] { reopened.importMail("message", {task, invalid}); });
        CHECK(!reopened.hasMailImport("message") && reopened.list().size() == 3);
        CHECK(reopened.importMail("message", {task}));
        CHECK(!reopened.importMail("message", {task}));
        CHECK(reopened.hasMailImport("message") && reopened.list().size() == 4);
        task.meeting = true;
        task.end = *task.due + std::chrono::hours{1};
        task = reopened.put(task);
        CHECK(reopened.get(task.id).end == task.end);
        Store desktop(path);
        desktop.markMeetingNotified(task);
        CHECK(reopened.get(task.id).meetingNotified);
        CHECK(reopened.get(task.id).revision == task.revision);
        task.progress = "资料已准备";
        task = reopened.put(task);
        CHECK(task.meetingNotified);
        auto old = task;
        *task.due += std::chrono::minutes{45};
        task = reopened.put(task);
        CHECK(!task.meetingNotified);
        desktop.markMeetingNotified(old);
        CHECK(!reopened.get(task.id).meetingNotified);
        desktop.markMeetingNotified(task);
    }
    {
        Store restarted(path);
        bool found = false;
        for (auto& task : restarted.list(View::all)) {
            if (!task.meeting) continue;
            CHECK(task.meetingNotified);
            task.meeting = false;
            task.end.reset();
            CHECK(!restarted.put(task).meetingNotified);
            CHECK(!restarted.get(task.id).meetingNotified);
            found = true;
        }
        CHECK(found);
    }
    fs::remove(path);
    std::cout << "SQLite persistence and conflict checks passed.\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
