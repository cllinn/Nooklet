#pragma once
#include "core/task.hpp"
#include <vector>

struct sqlite3;

namespace nooklet {

enum class View { active, archive, all };

class Store {
public:
    explicit Store(const std::string& utf8Path);
    ~Store();
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;
    Task put(Task task); // revision == 0 only on insert
    bool hasMailImport(const std::string& messageKey) const;
    bool importMail(const std::string& messageKey, const std::vector<Task>& tasks);
    Task get(Id id) const;
    std::vector<Task> list(View view = View::active) const;
    void markMeetingNotified(const Task& task);
    Reminders reminders() const;
    void setReminders(const Reminders& options, const Reminders& expected);
    std::string selectionShortcut() const;
    void saveDesktopSettings(const Reminders& options, const Reminders& expected, const std::string& shortcut);
    std::string windowState() const;
    void saveWindowState(const std::string& value);
    std::int64_t dataVersion() const;
private:
    sqlite3* db_ = nullptr;
};

} // namespace nooklet
