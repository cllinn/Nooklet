#include "storage/store.hpp"
#ifdef _WIN32
#include <windows.h>
#include <winsqlite/winsqlite3.h>
#else
#include <sqlite3.h>
#endif

namespace nooklet {
namespace {
void require(sqlite3* db, int rc) {
    if (rc != SQLITE_OK)
        throw std::runtime_error(db ? sqlite3_errmsg(db) : "无法打开数据库");
}

void exec(sqlite3* db, const char* sql) {
    require(db, sqlite3_exec(db, sql, nullptr, nullptr, nullptr));
}

class Query {
    sqlite3* db;
    sqlite3_stmt* stmt = nullptr;
public:
    Query(sqlite3* connection, const char* sql) : db(connection) {
        require(db, sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr));
    }
    ~Query() { sqlite3_finalize(stmt); }
    Query(const Query&) = delete;
    Query& operator=(const Query&) = delete;
    void bind(int index, std::int64_t v) { require(db, sqlite3_bind_int64(stmt, index, v)); }
    void bind(int index, const std::string& v) {
        require(db, sqlite3_bind_text(stmt, index, v.data(), static_cast<int>(v.size()), SQLITE_TRANSIENT));
    }
    void bind(int index, std::optional<Time> v) {
        if (v) bind(index, formatTime(*v));
        else require(db, sqlite3_bind_null(stmt, index));
    }
    bool next() {
        const auto rc = sqlite3_step(stmt);
        if (rc == SQLITE_DONE) return false;
        if (rc != SQLITE_ROW) require(db, rc);
        return true;
    }
    std::int64_t number(int n) const { return sqlite3_column_int64(stmt, n); }
    std::string text(int n) const {
        auto p = sqlite3_column_text(stmt, n);
        return p ? reinterpret_cast<const char*>(p) : "";
    }
    std::optional<Time> time(int n) const {
        if (sqlite3_column_type(stmt, n) == SQLITE_NULL) return std::nullopt;
        return parseTime(text(n));
    }
    Task task() const {
        Task t;
        t.id = number(0);
        t.title = text(1);
        t.created = parseTime(text(2));
        t.due = time(3);
        t.end = time(4);
        t.owner = text(5) == "ai" ? Owner::ai : Owner::user;
        const auto state = text(6);
        t.state = state == "done" ? State::done : state == "doing" ? State::doing : State::todo;
        t.progress = text(7);
        t.muted = number(8) != 0;
        t.completed = time(9);
        t.revision = number(10);
        t.meeting = number(11) != 0;
        t.meetingNotified = number(12) != 0;
        validate(t);
        return t;
    }
};

std::int64_t scalar(sqlite3* db, const char* sql) {
    Query q(db, sql);
    if (!q.next()) throw std::runtime_error("无法读取数据库版本");
    return q.number(0);
}

void initialize(sqlite3* db) {
    auto version = scalar(db, "PRAGMA user_version");
    if (version > 5) throw std::runtime_error("请升级 Nooklet 后再打开新版数据库");
    if (version == 5) return;
    // Two processes may be starting simultaneously, so check again inside the lock.
    exec(db, "BEGIN IMMEDIATE");
    if (scalar(db, "PRAGMA user_version") == 0) {
        exec(db, R"sql(
            CREATE TABLE tasks(
              id INTEGER PRIMARY KEY,
              title TEXT NOT NULL,
              created TEXT NOT NULL,
              due TEXT,
              owner TEXT NOT NULL CHECK(owner IN ('user', 'ai')),
              state TEXT NOT NULL CHECK(state IN ('todo', 'doing', 'done')),
              progress TEXT NOT NULL,
              muted INTEGER NOT NULL CHECK(muted IN (0,1)),
              completed TEXT,
              revision INTEGER NOT NULL DEFAULT 1,
              CHECK((state = 'done') = (completed IS NOT NULL))
            );
            CREATE INDEX active_due ON tasks(due IS NULL, due, id) WHERE state <> 'done';
            CREATE INDEX archive_time ON tasks(completed DESC, id DESC) WHERE state = 'done';
            CREATE TABLE reminders(
              id INTEGER PRIMARY KEY CHECK(id = 1), red INTEGER NOT NULL, yellow INTEGER NOT NULL,
              lead INTEGER NOT NULL, previous INTEGER NOT NULL
            );
            INSERT INTO reminders VALUES(1,1,1,30,990);
            CREATE TABLE desktop(id INTEGER PRIMARY KEY CHECK(id = 1), rect TEXT NOT NULL);
            INSERT INTO desktop VALUES(1,'');
            PRAGMA user_version = 1;
        )sql");
    }
    if (scalar(db, "PRAGMA user_version") == 1) {
        exec(db, R"sql(
            CREATE TABLE mail_imports(message_key TEXT PRIMARY KEY);
            PRAGMA user_version = 2;
        )sql");
    }
    if (scalar(db, "PRAGMA user_version") == 2) {
        exec(db, R"sql(
            ALTER TABLE desktop ADD COLUMN selection_shortcut TEXT NOT NULL DEFAULT '';
            PRAGMA user_version = 3;
        )sql");
    }
    if (scalar(db, "PRAGMA user_version") == 3) {
        exec(db, R"sql(
            ALTER TABLE tasks ADD COLUMN meeting INTEGER NOT NULL DEFAULT 0
                CHECK(meeting IN (0,1) AND (meeting=0 OR due IS NOT NULL));
            ALTER TABLE tasks ADD COLUMN meeting_notified INTEGER NOT NULL DEFAULT 0;
            PRAGMA user_version = 4;
        )sql");
    }
    if (scalar(db, "PRAGMA user_version") == 4) {
        exec(db, R"sql(
            ALTER TABLE tasks ADD COLUMN task_end TEXT;
            PRAGMA user_version = 5;
        )sql");
    }
    exec(db, "COMMIT");
}

constexpr auto columns = "SELECT id,title,created,due,task_end,owner,state,progress,muted,completed,revision,"
                         "meeting,meeting_notified FROM tasks ";
} // namespace

Store::Store(const std::string& path) {
    try {
        require(db_, sqlite3_open_v2(path.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr));
        require(db_, sqlite3_busy_timeout(db_, 3000));
        initialize(db_);
    } catch (...) {
        if (db_) sqlite3_close(db_);
        throw;
    }
}

Store::~Store() { sqlite3_close(db_); }

Task Store::put(Task task) {
    validate(task);
    const bool insert = !task.id;
    Query q(db_, insert ?
        "INSERT INTO tasks(title,created,due,task_end,owner,state,progress,muted,completed,meeting) VALUES(?,?,?,?,?,?,?,?,?,?)" :
        "UPDATE tasks SET title=?,created=?,due=?,task_end=?,owner=?,state=?,progress=?,muted=?,completed=?,"
        "meeting=?10,meeting_notified=CASE WHEN meeting=?10 AND due IS ?3 AND task_end IS ?4 THEN meeting_notified ELSE 0 END,"
        "revision=revision+1 WHERE id=? AND revision=?");
    q.bind(1, task.title);
    q.bind(2, formatTime(task.created));
    q.bind(3, task.due);
    q.bind(4, task.end);
    q.bind(5, name(task.owner));
    q.bind(6, name(task.state));
    q.bind(7, task.progress);
    q.bind(8, task.muted);
    q.bind(9, task.completed);
    q.bind(10, task.meeting);
    if (!insert) {
        q.bind(11, task.id);
        q.bind(12, task.revision);
    }
    q.next();
    if (!sqlite3_changes(db_)) throw Conflict("其他窗口或 Agent 已更新此任务，请重新打开后再编辑。");
    if (insert) task.id = sqlite3_last_insert_rowid(db_);
    task.meetingNotified = !insert && task.meeting && get(task.id).meetingNotified;
    task.revision = insert ? 1 : task.revision + 1;
    return task;
}

void Store::markMeetingNotified(const Task& task) {
    // A reminder must neither invalidate an open editor nor silence a rescheduled meeting.
    Query q(db_, "UPDATE tasks SET meeting_notified=1 WHERE id=? AND meeting=1 AND due=? AND task_end IS ?3");
    q.bind(1, task.id);
    q.bind(2, task.due);
    q.bind(3, task.end);
    q.next();
}

bool Store::hasMailImport(const std::string& messageKey) const {
    Query query(db_, "SELECT 1 FROM mail_imports WHERE message_key=?");
    query.bind(1, messageKey);
    return query.next();
}

bool Store::importMail(const std::string& messageKey, const std::vector<Task>& tasks) {
    exec(db_, "BEGIN IMMEDIATE");
    try {
        Query insert(db_, "INSERT OR IGNORE INTO mail_imports(message_key) VALUES(?)");
        insert.bind(1, messageKey);
        insert.next();
        const bool imported = sqlite3_changes(db_) != 0;
        if (imported) {
            for (const auto& task : tasks) {
                if (task.id || task.revision) throw Invalid("邮件只可创建新任务");
                put(task);
            }
        }
        exec(db_, "COMMIT");
        return imported;
    } catch (...) {
        sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

Task Store::get(Id id) const {
    Query q(db_, (std::string(columns) + "WHERE id=?").c_str());
    q.bind(1, id);
    if (!q.next()) throw Missing("找不到任务 #" + std::to_string(id));
    return q.task();
}

std::vector<Task> Store::list(View view) const {
    const char* filter = view == View::archive ? "WHERE state='done' ORDER BY completed DESC,id DESC" :
                         view == View::active ? "WHERE state<>'done' ORDER BY due IS NULL,due,id" :
                         "ORDER BY state='done',due IS NULL,due,id";
    Query q(db_, (std::string(columns) + filter).c_str());
    std::vector<Task> rows;
    while (q.next()) rows.push_back(q.task());
    return rows;
}

Reminders Store::reminders() const {
    Query q(db_, "SELECT red,yellow,lead,previous FROM reminders WHERE id=1");
    if (!q.next()) throw std::runtime_error("找不到提醒设置");
    Reminders result{q.number(0) != 0, q.number(1) != 0,
                     static_cast<int>(q.number(2)), static_cast<int>(q.number(3))};
    validate(result);
    return result;
}

void Store::setReminders(const Reminders& opts, const Reminders& expected) {
    validate(opts);
    Query q(db_, "UPDATE reminders SET red=?,yellow=?,lead=?,previous=? "
                 "WHERE id=1 AND red=? AND yellow=? AND lead=? AND previous=?");
    int i = 1;
    for (auto& v : {opts, expected}) {
        q.bind(i++, v.red);
        q.bind(i++, v.yellow);
        q.bind(i++, v.leadMinutes);
        q.bind(i++, v.previousDayMinute);
    }
    q.next();
    if (!sqlite3_changes(db_)) throw Conflict("提醒设置已更改，请重新打开设置。");
}

std::string Store::selectionShortcut() const {
    Query q(db_, "SELECT selection_shortcut FROM desktop WHERE id=1");
    return q.next() ? q.text(0) : "";
}

void Store::saveDesktopSettings(const Reminders& options, const Reminders& expected, const std::string& shortcut) {
    exec(db_, "BEGIN IMMEDIATE");
    try {
        if (options != expected) setReminders(options,expected);
        Query q(db_, "UPDATE desktop SET selection_shortcut=? WHERE id=1");
        q.bind(1, shortcut);
        q.next();
        exec(db_, "COMMIT");
    } catch (...) {
        sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::string Store::windowState() const {
    Query q(db_, "SELECT rect FROM desktop WHERE id=1");
    return q.next() ? q.text(0) : "";
}

void Store::saveWindowState(const std::string& value) {
    Query q(db_, "UPDATE desktop SET rect=? WHERE id=1");
    q.bind(1, value);
    q.next();
}

std::int64_t Store::dataVersion() const { return scalar(db_, "PRAGMA data_version"); }
} // namespace nooklet
