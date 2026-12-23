#include "storage/store.hpp"
#include "windows/platform.hpp"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <iostream>
#include <map>
#include <utility>
#include <vector>

using namespace nooklet;
namespace {
using Strings = std::vector<std::string>;
const char* help = R"(Nooklet )" NOOKLET_VERSION R"(
nooklet add TITLE [fields]
nooklet list [--view active|archive|all] [--owner user|ai] [--search TEXT]
nooklet get ID
nooklet update ID [fields] [--if-revision N]
nooklet done ID [--if-revision N]
nooklet restore ID [--if-revision N]
nooklet settings [--red on|off] [--lead 0..1440] [--yellow on|off] [--previous HH:mm]
nooklet mail-seen SHA256
nooklet mail-import SHA256 < UTF8_TASK_ROWS

Fields: --title TEXT (update only), --type task|schedule, --created TIME, --due TIME|none, --end TIME, --owner user|ai,
        --state todo|doing, --progress TEXT, --clear-progress, --mute on|off
Time:   YYYY-MM-DDTHH:mm (local). Omit --due for the next 17:00 on add.
        For schedules --due is the start time and --end is the end time.
Output: UTF-8 JSON. Exit 0 success, 2 invalid input, 3 missing ID, 4 conflict, 1 other.
)";

std::string quote(std::string_view s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (c < 0x20) {
            constexpr char hex[] = "0123456789abcdef";
            out += "\\u00";
            out += hex[c >> 4];
            out += hex[c & 15];
        } else out += static_cast<char>(c);
    }
    return out + '"';
}
std::string jsonTime(std::optional<Time> t) { return t ? quote(formatTime(*t)) : "null"; }
const char* boolean(bool v) { return v ? "true" : "false"; }

std::string json(const Task& t, const Reminders& r, Time at) {
    return "{\"id\":" + std::to_string(t.id) + ",\"title\":" + quote(t.title) +
           ",\"type\":" + quote(t.meeting ? "schedule" : "task") +
           ",\"created\":" + jsonTime(t.created) + ",\"due\":" + jsonTime(t.due) +
           ",\"end\":" + jsonTime(t.end) +
           ",\"owner\":" + quote(name(t.owner)) + ",\"state\":" + quote(name(t.state)) +
           ",\"progress\":" + quote(t.progress) + ",\"muted\":" + boolean(t.muted) +
           ",\"completed\":" + jsonTime(t.completed) + ",\"revision\":" + std::to_string(t.revision) +
           ",\"alert\":" + quote(name(reminder(t, r, at))) +
           ",\"overdue\":" + boolean(!t.meeting && t.state != State::done && t.due && at > *t.due) + "}";
}
std::string json(const Reminders& r) {
    return std::string("{\"red\":") + boolean(r.red) + ",\"lead\":" + std::to_string(r.leadMinutes)
         + ",\"yellow\":" + boolean(r.yellow) + ",\"previous\":" + quote(formatClock(r.previousDayMinute)) + "}";
}

void print(const std::string& message, bool error = false) {
    HANDLE handle = GetStdHandle(error ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    DWORD mode{};
    auto line = message + "\n";
    if (GetConsoleMode(handle, &mode)) {
        const auto w = win::wide(line);
        for (size_t offset = 0; offset < w.size();) {
            DWORD written{};
            const auto count = static_cast<DWORD>(std::min<size_t>(w.size() - offset, 16384));
            if (!WriteConsoleW(handle, w.data() + offset, count, &written, nullptr) || !written) break;
            offset += written;
        }
    } else {
        std::fwrite(line.data(), 1, line.size(), error ? stderr : stdout);
    }
}

Id number(const std::string& value, Id minimum = 1) {
    Id id{};
    auto end = value.data() + value.size();
    auto result = std::from_chars(value.data(), end, id);
    if (result.ec != std::errc{} || result.ptr != end || id < minimum)
        throw Invalid("数字参数无效 " + value);
    return id;
}
bool switchValue(const std::string& value) {
    if (value == "on") return true;
    if (value == "off") return false;
    throw Invalid("开关值需为 on 或 off");
}
Owner owner(const std::string& value) {
    if (value == "ai") return Owner::ai;
    if (value == "user") return Owner::user;
    throw Invalid("负责人需为 user 或 ai");
}

class Options {
    std::map<std::string, std::string> options;
public:
    Options(const Strings& args, size_t begin) {
        for (auto i = begin; i < args.size(); ++i) {
            const auto& key = args[i];
            if (!key.starts_with("--")) throw Invalid("多余的参数 " + key);
            if (options.contains(key)) throw Invalid("重复的参数 " + key);
            if (key == "--clear-progress") options[key] = "on";
            else {
                if (i + 1 >= args.size()) throw Invalid(key + " 缺少参数值");
                options[key] = args[++i];
            }
        }
    }
    bool empty() const { return options.empty(); }
    std::optional<std::string> take(const std::string& key) {
        auto item = options.extract(key);
        if (item.empty()) return {};
        return std::move(item.mapped());
    }
    void check() const {
        if (!empty()) throw Invalid("不支持的参数 " + options.begin()->first);
    }
};

void fields(Task& t, Options& opts) {
    if (auto v = opts.take("--type")) {
        if (*v == "task") { t.meeting = false; t.end.reset(); }
        else if (*v == "schedule" || *v == "meeting") t.meeting = true;
        else throw Invalid("类型需为 task 或 schedule");
    }
    if (auto v = opts.take("--created")) t.created = parseTime(*v);
    if (auto v = opts.take("--due")) {
        if (*v == "none") t.due.reset();
        else t.due = parseTime(*v);
    }
    if (auto v = opts.take("--end")) {
        if (*v == "none") t.end.reset();
        else t.end = parseTime(*v);
    }
    if (auto v = opts.take("--owner")) t.owner = owner(*v);
    if (auto v = opts.take("--state")) {
        if (*v == "todo") t.state = State::todo;
        else if (*v == "doing") t.state = State::doing;
        else throw Invalid("状态需为 todo 或 doing，完成请用 done");
    }
    auto note = opts.take("--progress");
    if (opts.take("--clear-progress")) {
        if (note) throw Invalid("不能同时写入和清除进度说明");
        t.progress.clear();
    } else if (note) t.progress = *note;
    if (auto v = opts.take("--mute")) t.muted = switchValue(*v);
}

std::string mailCommand(const Strings& args, const std::string& path, Store& db) {
    if (args.size() != 2 || args[1].size() != 64 ||
        args[1].find_first_not_of("0123456789abcdef") != std::string::npos)
        throw Invalid("需要小写 SHA-256 邮件标识");
    const auto& key = args[1];
    if (args[0] == "mail-seen")
        return std::string("{\"seen\":") + boolean(db.hasMailImport(key)) + "}";

    // Each UTF-8 line contains a title, optional local deadline and source excerpt.
    std::vector<Task> tasks;
    const auto created = now();
    std::string line;
    while (std::getline(std::cin, line)) {
        const auto titleEnd = line.find('\t');
        const auto dueEnd = titleEnd == std::string::npos ? titleEnd : line.find('\t', titleEnd + 1);
        if (tasks.size() >= 8 || line.size() > 8192 || dueEnd == std::string::npos ||
            dueEnd + 1 == line.size())
            throw Invalid("邮件任务行无效");
        auto task = draft(created);
        const auto due = line.substr(titleEnd + 1, dueEnd - titleEnd - 1);
        task.due = due.empty() ? std::optional<Time>{} : parseTime(due);
        task.title = line.substr(0, titleEnd);
        task.progress = line.substr(dueEnd + 1);
        validate(task);
        tasks.push_back(std::move(task));
    }
    if (!std::cin.eof()) throw std::runtime_error("无法读取邮件任务");
    const bool added = db.importMail(key, tasks);
    if (added && !tasks.empty()) win::notifyDesktop(path);
    return std::string("{\"imported\":") + boolean(added) +
           ",\"tasks\":" + std::to_string(added ? tasks.size() : 0) + "}";
}

std::string run(const Strings& args) {
    if (args.empty() || args.front() == "help" || args.front() == "--help") return help;
    const auto& cmd = args[0];
    if (cmd == "--version") return NOOKLET_VERSION;
    if (cmd == "mail-seen" || cmd == "mail-import") {
        const auto path = win::databasePath();
        Store db(path);
        return mailCommand(args, path, db);
    }
    const bool readGroup = cmd == "settings" || cmd == "list";
    if (!readGroup && cmd != "get" && cmd != "add" && cmd != "update" && cmd != "done" && cmd != "restore")
        throw Invalid("未知命令，请参阅 nooklet --help");
    if (!readGroup && args.size() < 2) throw Invalid(cmd == "add" ? "请提供任务名称" : "请提供任务 ID");
    Options opts(args, readGroup ? 1 : 2);
    const auto path = win::databasePath();
    Store db(path);
    const auto r = db.reminders();
    const auto at = now();

    if (cmd == "settings") {
        if (opts.empty()) return json(r);
        auto current = r;
        if (auto v = opts.take("--red")) current.red = switchValue(*v);
        if (auto v = opts.take("--yellow")) current.yellow = switchValue(*v);
        if (auto v = opts.take("--lead")) {
            auto n = number(*v, 0);
            if (n > 1440) throw Invalid("提前量最多为 1440 分钟");
            current.leadMinutes = static_cast<int>(n);
        }
        if (auto v = opts.take("--previous")) current.previousDayMinute = parseClock(*v);
        opts.check();
        db.setReminders(current, r);
        win::notifyDesktop(path);
        return json(current);
    }
    if (cmd == "list") {
        const auto view = opts.take("--view").value_or("active");
        if (view != "active" && view != "archive" && view != "all")
            throw Invalid("视图需为 active、archive 或 all");
        std::optional<Owner> who;
        if (auto v = opts.take("--owner")) who = owner(*v);
        auto search = opts.take("--search");
        opts.check();
        std::string out = "[";
        for (const auto& t : db.list(view == "active" ? View::active : view == "all" ? View::all : View::archive)) {
            if ((who && t.owner != *who) || (search && t.title.find(*search) == std::string::npos)) continue;
            if (out.size() > 1) out += ",";
            out += json(t, r, at);
        }
        return out + "]";
    }
    auto t = cmd == "add" ? draft(at) : db.get(number(args[1]));
    if (cmd == "get") {
        opts.check();
        return json(t, r, at);
    }
    if (cmd == "add") {
        t.title = args[1];
        fields(t, opts);
    } else {
        if (auto v = opts.take("--if-revision"); v && number(*v) != t.revision)
            throw Conflict("版本已更改，请重新查询任务");
        if (cmd == "update") {
            if (t.state == State::done) throw Conflict("任务已归档，编辑前请先恢复");
            if (opts.empty()) throw Invalid("请指定要修改的字段");
            if (auto v = opts.take("--title")) t.title = *v;
            fields(t, opts);
        } else {
            opts.check();
            if (cmd == "done") {
                if (t.state == State::done) return json(t, r, at);
                finish(t, at);
            } else {
                if (t.state != State::done) return json(t, r, at);
                reopen(t);
            }
        }
    }
    opts.check();
    t = db.put(t);
    win::notifyDesktop(path);
    return json(t, r, at);
}

int failure(int code, const std::exception& e) {
    print("{\"code\":" + std::to_string(code) + ",\"error\":" + quote(e.what()) + "}", true);
    return code;
}
} // namespace

int wmain(int argc, wchar_t** argv) try {
    Strings args;
    for (int i = 1; i < argc; ++i) args.push_back(win::utf8(argv[i]));
    print(run(args));
    return 0;
} catch (const Invalid& e) { return failure(2, e); }
  catch (const Missing& e) { return failure(3, e); }
  catch (const Conflict& e) { return failure(4, e); }
  catch (const std::exception& e) { return failure(1, e); }
