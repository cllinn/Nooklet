#pragma once
#include "storage/store.hpp"
#include "windows/paint.hpp"
#include "windows/platform.hpp"
#include "windows/selection.hpp"
#include <commctrl.h>
#include <chrono>
#include <shellapi.h>
#include <map>
#include <vector>

namespace nooklet::win {

enum class Page { tasks, edit, settings, archive, calendar };
enum class Action {
    none, back, pin, settings, close, add, row, done, restore, save, cancel, autostart,
    user, ai, todo, doing, undated, mute, red, yellow, archive, undo, scrollbar, exitApp, mailInbox,
    taskType, meetingType, earlier, later, calendar, prevMonth, nextMonth, today, pickDay
};
struct Target {
    Action action = Action::none;
    Id id = 0;
    bool operator==(const Target&) const = default;
};
struct Button {
    RECT box;
    Target target;
};

enum Field : int { title = 101, created, due, end, progress, lead, shortcut,
                   createdHour, createdMinute, dueHour, dueMinute, endHour, endMinute, previousHour, previousMinute };

struct Draft {
    Task task;
    bool undated = false;
    bool autostart{};
    Reminders prefs;
    Reminders original;
    std::wstring shortcutText;
    std::map<Field, HWND> controls;
    Field wheelField{};
};

struct SettingsDraft {
    Reminders prefs, original;
    std::wstring shortcutText;
    bool autostart{};
};

struct CalendarView {
    std::chrono::local_days day;
    Placement alternate; // Swap the calendar and compact window placements on entry/exit.
};

struct DockSlide {
    using Clock = std::chrono::steady_clock;
    Clock::time_point started{};
    double from{}, reveal{}, durationMs{};
    bool opening{}, detachOnOpen{};
    HDC image{};
    HBITMAP bitmap{};
    HGDIOBJ previous{};

    DockSlide() = default;
    DockSlide(const DockSlide&) = delete;
    DockSlide& operator=(const DockSlide&) = delete;
    ~DockSlide() { clear(); }
    void clear();
    bool active() const { return image != nullptr; }
};

class Window {
public:
    explicit Window(const std::string& path);
    HWND create(bool tray = true);
    bool accelerators(const MSG& msg);
    HWND handle() const { return hwnd; }
private:
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT event(UINT, WPARAM, LPARAM);
    void initialize();
    void setTray(bool add);
    void updateTrayShortcut();
    void selectionNotice(const std::wstring& text, DWORD icon) const;
    void notifyMeetings();
    void tick();
    void startSelection();
    void finishSelection();
    void menu();
    void openWidget();
    void show();
    void fold();
    void startSlide(bool opening);
    void advanceSlide();
    void settleSlide(bool expanded);
    void renderSlide(HDC dc);
    void renderPanel(HDC dc);
    COLORREF handleColor() const;
    void moveEnd(RECT box);
    void resetGeometry();
    void placeWindow();
    void savePlacement();
    void choosePage(Page newPage, const Task* t = nullptr);
    void reload();
    void redraw();
    void paint(HDC dc);
    void header(Canvas& c);
    void list(Canvas& c);
    void calendar(Canvas& c);
    void selectDay(std::chrono::local_days day);
    void changeMonth(int delta);
    void openCalendar();
    void editor(Canvas& c);
    void settings(Canvas& c);
    void footer(Canvas& c);
    void action(Target t);
    void select(int direction);
    void scroll(int delta);
    void pointerMove(POINT pt);
    void trackFold();
    void cancelFold();
    void showError(const std::exception& e);
    void commitForm();
    void commitSettings();
    Reminders readReminders() const;
    std::wstring readShortcutText() const;
    void makeFields();
    void makeClock(Field hour, Field minute, int value);
    void drawClock(Canvas& c, Field hour, Field minute);
    RECT wheelBox(Field field) const;
    bool rollClock(WPARAM wp, LPARAM lp);
    void stepClock(Field field, int amount);
    int readClock(Field hour, Field minute) const;
    void layoutFields();
    void clearFields();
    HWND control(Field field, DWORD style, const wchar_t* type);
    void addTarget(RECT box, Action a, Id id = 0);
    Target hit(POINT pt) const;
    void iconButton(Canvas&, int cx, int cy, Action, Icon, bool active = false);
    void toggle(Canvas&, int cx, int cy, bool active, Action a);
    void segment(Canvas&, RECT r, Action first, Action second, bool right, const wchar_t*, const wchar_t*);
    void pill(Canvas&, RECT box, Action, const wchar_t*, bool primary);
    void scrollHandle(Canvas& c, int from, int to);
    void configureTips();
    void changeTask(Task task, bool complete);
    void toast(const Task& task);
    bool inForm() const { return page == Page::edit || page == Page::settings; }
    bool canFold() const { return page == Page::tasks || page == Page::archive; }
    int formHeight() const;
    int formWidth() const;
    int bodyY(int designY) const;
    RECT fieldBox(int x, int y, int width, int height) const;
    int unit(int size) const { return px(size, place.dpi); }
    int logical(int size) const { return dip(size, place.dpi); }
    POINT logicalPoint(LPARAM lp) const;
    RECT windowBox() const;

    HWND hwnd{}, tooltip{};
    std::wstring className;
    Store db;
    Placement place;
    DockSlide slide;
    Reminders prefs;
    Time clock = now();
    std::vector<Task> tasks;
    std::vector<Task> archived;
    std::int64_t knownVersion = 0;
    Page page = Page::tasks;
    Draft editing;
    std::optional<SettingsDraft> settingsDraft;
    bool startsWithWindows{};
    std::optional<CalendarView> preview;
    Fonts fonts;
    std::vector<Button> targets;
    Target hot{}, pressed{};
    POINT cursor{-1,-1};
    RECT moveStart{};
    int w{}, h{}; // current viewport in device-independent units
    int offset{}, maxOffset{}, wheelRemainder{};
    int thumbY{}, thumbH{}, dragY{}, dragOffset{};
    int totalY{}, viewH{};
    std::vector<std::pair<int, int>> spans;
    std::vector<std::pair<std::wstring, std::wstring>> titles;
    int layoutWidth = -1;
    unsigned layoutDpi = 0;
    Id selected{};
    std::optional<Task> recent;
    bool folded{}, moving{}, adjusting{}, useTray{}, trayReady{}, menuOpen{}, handlingError{};
    bool trackingMouse{}, changedBySizing{}, trackingThumb{}, foldPending{};
    UINT taskbarCreated{};
    NOTIFYICONDATAW trayData{};
    std::future<Task> pendingSelection;
    Shortcut selectionShortcut;
    int selectionHotkeyId{};
};

class GraphicsSession {
    ULONG_PTR token = 0;
public:
    GraphicsSession();
    ~GraphicsSession();
};

} // namespace nooklet::win
