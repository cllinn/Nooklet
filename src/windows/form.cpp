#include "windows/window.hpp"
#include <algorithm>
#include <charconv>

namespace nooklet::win {
namespace {
using namespace color;
using namespace std::chrono;

std::wstring contents(HWND edit) {
    std::wstring text(GetWindowTextLengthW(edit) + 1, L'\0');
    const int length = GetWindowTextW(edit,text.data(),static_cast<int>(text.size()));
    text.resize(length);
    return text;
}

void setTime(HWND control, Time time) {
    auto day = floor<days>(time);
    year_month_day ymd{day};
    const auto minute = (time - day).count();
    SYSTEMTIME t{};
    t.wYear = static_cast<WORD>(int(ymd.year()));
    t.wMonth = static_cast<WORD>(unsigned(ymd.month()));
    t.wDay = static_cast<WORD>(unsigned(ymd.day()));
    t.wHour = static_cast<WORD>(minute / 60);
    t.wMinute = static_cast<WORD>(minute % 60);
    if (!DateTime_SetSystemtime(control,GDT_VALID,&t)) throw Invalid("无法显示日期");
}

Time readTime(HWND control) {
    SYSTEMTIME t{};
    if (DateTime_GetSystemtime(control,&t) != GDT_VALID) throw Invalid("请选择有效的时间");
    return local_days{year{t.wYear}/t.wMonth/t.wDay} + hours{t.wHour} + minutes{t.wMinute};
}

void cue(HWND control, const wchar_t* value) {
    SendMessageW(control,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(value));
}

void fieldFrame(Canvas& c, RECT box, HWND control) {
    c.round(box,10,paper,GetFocus() == control ? dim : stroke);
}

std::wstring forEditor(const std::string& text) {
    auto str = wide(text);
    std::wstring out;
    for (size_t i=0; i<str.size(); ++i) {
        if (str[i] == L'\n' && (i == 0 || str[i-1] != L'\r')) out += L'\r';
        out += str[i];
    }
    return out;
}
} // namespace

int Window::formWidth() const { return page == Page::edit ? 334 : 316; }
int Window::formHeight() const { return page == Page::edit ? 510 : 540; }
int Window::bodyY(int y) const {
    // Keep header and footer fixed when the monitor work area is short.
    const int ideal = formHeight();
    return h >= ideal ? y : 56 + MulDiv(y-56,std::max(1,h-125),ideal-125);
}
RECT Window::fieldBox(int x, int y, int width, int height) const {
    return rect(x,bodyY(y),width,bodyY(y+height)-bodyY(y));
}

HWND Window::control(Field field, DWORD style, const wchar_t* type) {
    auto child = CreateWindowExW(0,type,L"",WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,0,0,0,0,hwnd,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(field)),
                                 GetModuleHandleW(nullptr),nullptr);
    if (!child) throw std::runtime_error("无法创建输入控件");
    editing.controls.emplace(field,child);
    return child;
}

void Window::makeFields() {
    if (page == Page::edit) {
        const auto& t = editing.task;
        auto name = control(Field::title,ES_AUTOHSCROLL,L"EDIT");
        SendMessageW(name,EM_SETLIMITTEXT,4096,0);
        cue(name,L"需要做什么？");
        SetWindowTextW(name,wide(t.title).c_str());
        for (auto field : {Field::created,Field::due}) {
            auto date = control(field,DTS_SHORTDATEFORMAT,DATETIMEPICK_CLASSW);
            DateTime_SetFormat(date,L"yyyy'-'MM'-'dd  HH':'mm");
            setTime(date,field == Field::created ? t.created : t.due.value_or(defaultDue(clock)));
        }
        auto note = control(Field::progress,ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,L"EDIT");
        SendMessageW(note,EM_SETLIMITTEXT,16384,0);
        SetWindowTextW(note,forEditor(t.progress).c_str());
    } else if (page == Page::settings) {
        auto minutesField = control(Field::lead,ES_NUMBER | ES_CENTER,L"EDIT");
        SendMessageW(minutesField,EM_SETLIMITTEXT,4,0);
        SetWindowTextW(minutesField,std::to_wstring(editing.prefs.leadMinutes).c_str());
        auto picker = control(Field::previous,DTS_TIMEFORMAT,DATETIMEPICK_CLASSW);
        DateTime_SetFormat(picker,L"HH':'mm");
        setTime(picker, floor<days>(clock) + minutes{editing.prefs.previousDayMinute});
        auto hotkey = control(Field::shortcut,ES_AUTOHSCROLL | ES_CENTER,L"EDIT");
        SendMessageW(hotkey,EM_SETLIMITTEXT,40,0);
        SetWindowTextW(hotkey,editing.shortcutText.c_str());
    }
    layoutFields();
    if (page == Page::edit) {
        auto name = editing.controls.at(Field::title);
        SetFocus(name);
        SendMessageW(name,EM_SETSEL,0,-1);
    }
}

void Window::layoutFields() {
    for (const auto& [key, child] : editing.controls) {
        RECT area{};
        bool visible = true;
        int size = 14;
        switch (key) {
        case Field::title: area = rect(32,bodyY(94)-12,w-64,24); size = 16; break;
        case Field::created: area = fieldBox(w-218,139,198,32); break;
        case Field::due:
            area = fieldBox(w-218,184,198,32); visible = !editing.undated; break;
        case Field::progress: area = rect(31,bodyY(380),w-62,std::max(22,h-93-bodyY(380))); break;
        case Field::lead:
            area = rect(w-130,bodyY(138)-11,58,22); EnableWindow(child,editing.prefs.red); break;
        case Field::previous:
            area = fieldBox(w-121,235,101,33); EnableWindow(child,editing.prefs.yellow); break;
        case Field::shortcut:
            area = rect(w-205,bodyY(426)-11,177,22); break;
        }
        SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(fonts.get(unit(size),false)),TRUE);
        SetWindowPos(child,nullptr,unit(area.left),unit(area.top),unit(width(area)),unit(height(area)),
                     SWP_NOZORDER | SWP_NOACTIVATE | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    }
}

void Window::clearFields() {
    for (auto& pair : editing.controls) DestroyWindow(pair.second);
    editing = {};
}

void Window::toggle(Canvas& c, int x, int y, bool active, Action a) {
    auto track = rect(x-18,y-11,36,22);
    c.round(track,11,active ? ink : hot.action == a ? dim : RGB(199,200,201));
    c.circle(x+(active ? 7 : -7),y,8,paper,true);
    addTarget(rect(x-24,y-17,48,34),a);
}

void Window::segment(Canvas& c, RECT area, Action first, Action second, bool right,
                     const wchar_t* leftText, const wchar_t* rightText) {
    c.round(area,10,hover);
    const int middle = (area.right + area.left)/2;
    auto a = rect(area.left+3,area.top+3,middle-area.left-3,height(area)-6);
    auto b = rect(middle,area.top+3,area.right-middle-3,height(area)-6);
    c.round(right ? b : a,8,paper,line);
    c.label(leftText,a,13,right ? secondary : ink,!right,DT_CENTER);
    c.label(rightText,b,13,right ? ink : secondary,right,DT_CENTER);
    addTarget(a,first);
    addTarget(b,second);
}

void Window::editor(Canvas& c) {
    auto& t = editing.task;
    if (editing.controls.empty()) return;
    fieldFrame(c,fieldBox(20,70,w-40,46),editing.controls.at(Field::title));
    c.label(L"创建时间",fieldBox(21,134,92,42),14);
    c.label(L"截止时间",fieldBox(21,179,92,42),14);
    if (editing.undated)
        c.label(L"无截止时间",fieldBox(w-210,179,188,42),14,secondary,false,DT_RIGHT);
    addTarget(fieldBox(20,222,w-40,35),Action::undated);
    c.label(L"长期任务",fieldBox(21,222,110,35),14);
    toggle(c,w-40,bodyY(239),editing.undated,Action::undated);

    const int half = (w-52)/2;
    c.label(L"负责人",fieldBox(21,267,half,24),13,secondary);
    c.label(L"状态",fieldBox(33+half,267,half,24),13,secondary);
    segment(c,fieldBox(20,297,half,38),Action::user,Action::ai,t.owner == Owner::ai,L"用户",L"AI");
    segment(c,fieldBox(32+half,297,half,38),Action::todo,Action::doing,t.state == State::doing,L"待办",L"进行中");
    c.label(L"进度说明（选填）",fieldBox(21,342,w-147,24),13,secondary);
    auto mute = fieldBox(w-114,340,96,28);
    addTarget(mute,Action::mute);
    if (hot.action == Action::mute) c.round(mute,10,hover);
    const auto fg = t.muted ? ink : secondary;
    c.circle(w-92,bodyY(354),6,fg,t.muted);
    if (t.muted) c.icon(Icon::check,w-92,bodyY(354),paper,10,2.1f);
    c.label(L"不提醒",fieldBox(w-80,340,60,28),13,fg);
    fieldFrame(c,rect(20,bodyY(371),w-40,h-85-bodyY(371)),editing.controls.at(Field::progress));
    if (t.id) c.label(L"#"+std::to_wstring(t.id),rect(22,h-55,w-230,39),12,secondary);
}

void Window::settings(Canvas& c) {
    if (editing.controls.empty()) return;
    auto& r = editing.prefs;
    c.circle(27,bodyY(92),5,red,true);
    c.label(L"临近截止时标红",fieldBox(44,74,w-110,36),15,ink,true);
    addTarget(fieldBox(20,72,w-40,40),Action::red);
    toggle(c,w-40,bodyY(92),r.red,Action::red);
    c.label(L"提前提醒",fieldBox(22,120,120,36),14,secondary);
    fieldFrame(c,fieldBox(w-138,120,74,36),editing.controls.at(Field::lead));
    c.label(L"分钟",fieldBox(w-53,120,40,36),13,secondary);
    c.line(20,bodyY(176),w-20,bodyY(176),line);
    c.circle(27,bodyY(203),5,yellow,true);
    c.label(L"前一天标黄",fieldBox(44,185,w-110,36),15,ink,true);
    addTarget(fieldBox(20,183,w-40,40),Action::yellow);
    toggle(c,w-40,bodyY(203),r.yellow,Action::yellow);
    c.label(L"开始提醒",fieldBox(22,233,120,36),14,secondary);
    c.line(20,bodyY(289),w-20,bodyY(289),line);
    auto area = fieldBox(12,302,w-24,46);
    addTarget(area,Action::archive);
    if (hot.action == Action::archive) c.round(area,10,hover);
    c.icon(Icon::archive,31,bodyY(325),ink,19);
    c.label(L"查看已归档任务",fieldBox(51,303,w-101,44),14);
    c.icon(Icon::forward,w-31,bodyY(325),secondary,16);
    auto inbox = fieldBox(12,350,w-24,46);
    addTarget(inbox,Action::mailInbox);
    if (hot.action == Action::mailInbox) c.round(inbox,10,hover);
    c.icon(Icon::list,31,bodyY(373),ink,19);
    c.label(L"邮箱收件",fieldBox(51,351,w-101,44),14);
    c.icon(Icon::forward,w-31,bodyY(373),secondary,16);
    c.line(20,bodyY(400),w-20,bodyY(400),line);
    c.label(L"划词快捷键",fieldBox(21,409,84,34),14);
    fieldFrame(c,fieldBox(w-213,409,193,34),editing.controls.at(Field::shortcut));
    c.label(useTray && !selectionHotkeyId ? L"当前快捷键未生效，请更换" : L"输入至少两个修饰键，再加一个字母或数字",
            fieldBox(21,446,w-42,21),12,secondary);
    c.label(L"Nooklet  v" + wide(NOOKLET_VERSION),rect(21,h-55,w-224,40),12,secondary);
}

Reminders Window::readReminders() const {
    auto settings = editing.prefs;
    auto value = utf8(contents(editing.controls.at(Field::lead)));
    auto end = value.data()+value.size();
    auto result = std::from_chars(value.data(),end,settings.leadMinutes);
    if (result.ec != std::errc{} || result.ptr != end) throw Invalid("请填写提前提醒的分钟数");
    auto previousAt = readTime(editing.controls.at(Field::previous));
    settings.previousDayMinute = static_cast<int>((previousAt-floor<days>(previousAt)).count());
    validate(settings);
    return settings;
}

std::wstring Window::readShortcutText() const {
    return contents(editing.controls.at(Field::shortcut));
}

void Window::commitSettings() {
    const auto settings = readReminders();
    const auto proposed = parseShortcut(readShortcutText());
    if (proposed == selectionShortcut) {
        if (settings != editing.original) db.setReminders(settings,editing.original);
        if (useTray && !selectionHotkeyId && RegisterHotKey(hwnd,1,proposed.modifiers | MOD_NOREPEAT,proposed.key)) {
            selectionHotkeyId = 1;
            updateTrayShortcut();
        }
        return;
    }

    // Keep the current registration until the replacement is registered and saved.
    const int replacementId = selectionHotkeyId == 1 ? 2 : 1;
    if (useTray && !RegisterHotKey(hwnd,replacementId,proposed.modifiers | MOD_NOREPEAT,proposed.key)) {
        SetFocus(editing.controls.at(Field::shortcut));
        throw Invalid("这个快捷键不可用，可能已被其他程序占用。请选择另一组按键。");
    }
    try {
        db.saveDesktopSettings(settings,editing.original,utf8(formatShortcut(proposed)));
    } catch (...) {
        if (useTray) UnregisterHotKey(hwnd,replacementId);
        throw;
    }
    if (selectionHotkeyId) UnregisterHotKey(hwnd,selectionHotkeyId);
    selectionHotkeyId = useTray ? replacementId : 0;
    selectionShortcut = proposed;
    if (useTray) updateTrayShortcut();
}

void Window::commitForm() {
    auto& inputs = editing.controls;
    if (page == Page::edit) {
        auto task = editing.task;
        const auto text = contents(inputs.at(Field::title));
        auto first = text.find_first_not_of(L" \t\r\n　");
        if (first == std::wstring::npos) {
            SetFocus(inputs.at(Field::title));
            throw Invalid("请填写任务名称");
        }
        task.title = utf8(text.substr(first, text.find_last_not_of(L" \t\r\n　") - first + 1));
        task.created = readTime(inputs.at(Field::created));
        if (editing.undated) task.due.reset();
        else task.due = readTime(inputs.at(Field::due));
        auto progressText = contents(inputs.at(Field::progress));
        if (progressText != forEditor(task.progress)) task.progress = utf8(progressText);
        db.put(task);
    } else if (page == Page::settings) {
        commitSettings();
    }
    choosePage(Page::tasks);
}
} // namespace nooklet::win
