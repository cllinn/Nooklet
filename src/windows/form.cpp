#include "windows/window.hpp"
#include <algorithm>
#include <charconv>
#include <windowsx.h>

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

void setDate(HWND control, Time time) {
    auto day = floor<days>(time);
    year_month_day ymd{day};
    SYSTEMTIME t{};
    t.wYear = static_cast<WORD>(int(ymd.year()));
    t.wMonth = static_cast<WORD>(unsigned(ymd.month()));
    t.wDay = static_cast<WORD>(unsigned(ymd.day()));
    if (!DateTime_SetSystemtime(control,GDT_VALID,&t)) throw Invalid("无法显示日期");
}

local_days readDate(HWND control) {
    SYSTEMTIME t{};
    if (DateTime_GetSystemtime(control,&t) != GDT_VALID) throw Invalid("请选择有效的日期");
    return local_days{year{t.wYear}/t.wMonth/t.wDay};
}

bool isHour(Field field) {
    return field == createdHour || field == dueHour || field == endHour || field == previousHour;
}

int cycle(Field field, int number) {
    const int limit = isHour(field) ? 24 : 60;
    return (number % limit + limit) % limit;
}

std::wstring twoDigits(int value) {
    return (value < 10 ? L"0" : L"") + std::to_wstring(value);
}

int clockValue(HWND edit) {
    wchar_t digits[4]{};
    const int n = GetWindowTextW(edit,digits,4);
    if (n < 1 || n > 2) return -1;
    int value = 0;
    for (int i = 0; i < n; ++i) {
        if (digits[i] < L'0' || digits[i] > L'9') return -1;
        value = value * 10 + digits[i] - L'0';
    }
    return value < (isHour(static_cast<Field>(GetDlgCtrlID(edit))) ? 24 : 60) ? value : -1;
}

LRESULT CALLBACK clockEdit(HWND edit, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KILLFOCUS) {
        const int value = clockValue(edit);
        if (value >= 0 && value < 10) SetWindowTextW(edit,twoDigits(value).c_str());
    }
    auto result = DefSubclassProc(edit,msg,wp,lp);
    if (msg == WM_SETFOCUS || msg == WM_LBUTTONUP)
        SendMessageW(edit,EM_SETSEL,0,-1);
    return result;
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

int Window::formWidth() const { return page == Page::edit ? 352 : 316; }
int Window::formHeight() const { return page == Page::edit ? 680 : 590; }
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

void Window::makeClock(Field hour, Field minute, int value) {
    for (auto field : {hour,minute}) {
        auto edit = control(field,ES_NUMBER | ES_CENTER,L"EDIT");
        SendMessageW(edit,EM_SETLIMITTEXT,2,0);
        SetWindowTextW(edit,twoDigits(field == hour ? value / 60 : value % 60).c_str());
        SetWindowSubclass(edit,clockEdit,1,0);
    }
}

int Window::readClock(Field hour, Field minute) const {
    auto read = [&](Field field) {
        auto edit = editing.controls.at(field);
        const auto value = clockValue(edit);
        if (value < 0) {
            SetFocus(edit);
            throw Invalid(isHour(field) ? "小时应为 00 至 23" : "分钟应为 00 至 59");
        }
        return value;
    };
    return 60 * read(hour) + read(minute);
}

RECT Window::wheelBox(Field field) const {
    const int y = field == createdHour || field == createdMinute ? 156 :
                  field == dueHour || field == dueMinute ? 232 :
                  field == endHour || field == endMinute ? 308 : 251;
    return fieldBox(w-(isHour(field) ? 120 : 68),y-36,48,72);
}

void Window::stepClock(Field field, int amount) {
    auto edit = editing.controls.at(field);
    const int value = cycle(field,std::max(0,clockValue(edit)) + amount);
    SetWindowTextW(edit,twoDigits(value).c_str());
    if (edit == GetFocus()) SendMessageW(edit,EM_SETSEL,0,-1);
}

bool Window::rollClock(WPARAM wp, LPARAM lp) {
    POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    ScreenToClient(hwnd,&pt);
    pt = {logical(pt.x),logical(pt.y)};
    for (const auto& [field,edit] : editing.controls) {
        if (field < createdHour || !IsWindowEnabled(edit) || !(GetWindowLongPtrW(edit,GWL_STYLE) & WS_VISIBLE))
            continue;
        const auto box = wheelBox(field);
        if (!PtInRect(&box,pt)) continue;
        if (editing.wheelField != field) {
            editing.wheelField = field;
            wheelRemainder = 0;
        }
        wheelRemainder += GET_WHEEL_DELTA_WPARAM(wp);
        if (auto steps = wheelRemainder / WHEEL_DELTA) {
            stepClock(field,-steps);
            wheelRemainder %= WHEEL_DELTA;
        }
        return true;
    }
    return false;
}

void Window::drawClock(Canvas& c, Field hour, Field minute) {
    const auto box = wheelBox(hour);
    const int y = (box.top + box.bottom) / 2;
    c.label(L":",rect(w-76,y-12,12,24),15,ink,true,DT_CENTER);
    for (auto field : {hour,minute}) {
        const auto bounds = wheelBox(field);
        const auto edit = editing.controls.at(field);
        const bool enabled = IsWindowEnabled(edit);
        const auto value = clockValue(edit);
        const auto center = rect(bounds.left+4,y-14,40,28);
        c.round(center,8,enabled ? paper : hover,value < 0 ? red : GetFocus() == edit ? dim : stroke);
        if (!enabled || value < 0) continue;
        for (int step : {-1,1}) {
            const auto action = step < 0 ? Action::earlier : Action::later;
            RECT area = bounds;
            if (step < 0) area.bottom = center.top;
            else area.top = center.bottom;
            addTarget(area,action,field);
            const bool over = hot == Target{action,field};
            if (over) c.round(area,7,hover);
            c.label(twoDigits(cycle(field,value+step)),area,12,over ? ink : dim,false,DT_CENTER);
        }
    }
}

void Window::makeFields() {
    if (page == Page::edit) {
        const auto& t = editing.task;
        auto name = control(Field::title,ES_AUTOHSCROLL,L"EDIT");
        SendMessageW(name,EM_SETLIMITTEXT,4096,0);
        cue(name,L"输入任务或日程名称");
        SetWindowTextW(name,wide(t.title).c_str());
        for (auto field : {Field::created,Field::due,Field::end}) {
            auto date = control(field,DTS_SHORTDATEFORMAT,DATETIMEPICK_CLASSW);
            DateTime_SetFormat(date,L"yyyy'-'MM'-'dd");
            const auto value = field == Field::created ? t.created :
                field == Field::due ? t.due.value_or(defaultDue(clock)) : t.end.value_or(t.due.value_or(defaultDue(clock)) + hours{1});
            setDate(date,value);
            const int time = static_cast<int>((value-floor<days>(value)).count());
            if (field == Field::created) makeClock(createdHour,createdMinute,time);
            else if (field == Field::due) makeClock(dueHour,dueMinute,time);
            else makeClock(endHour,endMinute,time);
        }
        auto note = control(Field::progress,ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,L"EDIT");
        SendMessageW(note,EM_SETLIMITTEXT,16384,0);
        SetWindowTextW(note,forEditor(t.progress).c_str());
    } else if (page == Page::settings) {
        auto minutesField = control(Field::lead,ES_NUMBER | ES_CENTER,L"EDIT");
        SendMessageW(minutesField,EM_SETLIMITTEXT,4,0);
        SetWindowTextW(minutesField,std::to_wstring(editing.prefs.leadMinutes).c_str());
        makeClock(previousHour,previousMinute,editing.prefs.previousDayMinute);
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
        case Field::created: area = fieldBox(w-260,140,130,32); break;
        case Field::due:
            area = fieldBox(w-260,216,130,32); visible = editing.task.meeting || !editing.undated; break;
        case Field::end:
            area = fieldBox(w-260,292,130,32); visible = editing.task.meeting; break;
        case createdHour: case createdMinute: case dueHour: case dueMinute:
        case endHour: case endMinute:
        case previousHour: case previousMinute: {
            const auto box = wheelBox(key);
            area = rect(box.left+8,(box.top+box.bottom)/2-10,32,20);
            if (key == dueHour || key == dueMinute) visible = editing.task.meeting || !editing.undated;
            if (key == endHour || key == endMinute) visible = editing.task.meeting;
            if (key == previousHour || key == previousMinute) EnableWindow(child,editing.prefs.yellow);
            break;
        }
        case Field::progress: {
            const int top = editing.task.meeting ? 503 : 436;
            area = rect(31,bodyY(top),w-62,std::max(22,h-93-bodyY(top)));
            break;
        }
        case Field::lead:
            area = rect(w-130,bodyY(138)-11,58,22); EnableWindow(child,editing.prefs.red); break;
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
    c.label(L"创建时间",fieldBox(21,135,68,42),14);
    drawClock(c,createdHour,createdMinute);
    c.label(t.meeting ? L"开始时间" : L"截止时间",fieldBox(21,211,68,42),14);
    if (!t.meeting && editing.undated)
        c.label(L"无截止时间",fieldBox(w-210,211,188,42),14,secondary,false,DT_RIGHT);
    else drawClock(c,dueHour,dueMinute);
    if (t.meeting) {
        c.label(L"结束时间",fieldBox(21,287,68,42),14);
        drawClock(c,endHour,endMinute);
        std::wstring notice = L"已关闭本日程的所有提醒";
        if (!t.muted) {
            notice = L"开始前 " + std::to_wstring(scheduleLead.count()) + L" 分钟提醒";
            const int hour = clockValue(editing.controls.at(dueHour));
            const int minute = clockValue(editing.controls.at(dueMinute));
            if (hour >= 0 && minute >= 0) {
                const int at = hour * 60 + minute - static_cast<int>(scheduleLead.count());
                const auto atText = (at < 0 ? L"前一天 " : L"") + wide(formatClock((at+1440)%1440));
                notice += L"  " + atText;
            }
        }
        c.label(notice,fieldBox(21,354,w-42,35),14,secondary);
    } else {
        addTarget(fieldBox(20,278,w-40,35),Action::undated);
        c.label(L"长期任务",fieldBox(21,278,110,35),14);
        toggle(c,w-40,bodyY(295),editing.undated,Action::undated);
    }

    const int half = (w-52)/2;
    const int sectionY = t.meeting ? 399 : 323;
    c.label(L"负责人",fieldBox(21,sectionY,half,24),13,secondary);
    c.label(L"状态",fieldBox(33+half,sectionY,half,24),13,secondary);
    segment(c,fieldBox(20,sectionY+30,half,38),Action::user,Action::ai,t.owner == Owner::ai,L"用户",L"AI");
    segment(c,fieldBox(32+half,sectionY+30,half,38),Action::todo,Action::doing,t.state == State::doing,L"待办",L"进行中");
    c.label(L"进度说明（选填）",fieldBox(21,sectionY+75,w-147,24),13,secondary);
    auto mute = fieldBox(w-114,sectionY+73,96,28);
    addTarget(mute,Action::mute);
    if (hot.action == Action::mute) c.round(mute,10,hover);
    const auto fg = t.muted ? ink : secondary;
    c.circle(w-92,bodyY(sectionY+87),6,fg,t.muted);
    if (t.muted) c.icon(Icon::check,w-92,bodyY(410),paper,10,2.1f);
    c.label(L"不提醒",fieldBox(w-80,sectionY+73,60,28),13,fg);
    fieldFrame(c,rect(20,bodyY(sectionY+104),w-40,h-85-bodyY(sectionY+104)),editing.controls.at(Field::progress));
    if (t.id) c.label(L"#"+std::to_wstring(t.id),rect(22,h-55,w-230,39),12,secondary);
}

void Window::settings(Canvas& c) {
    if (editing.controls.empty()) return;
    auto& r = editing.prefs;
    c.circle(27,bodyY(92),5,red,true);
    c.label(L"临近截止或开会时标红",fieldBox(44,74,w-110,36),15,ink,true);
    addTarget(fieldBox(20,72,w-40,40),Action::red);
    toggle(c,w-40,bodyY(92),r.red,Action::red);
    c.label(L"提前标红",fieldBox(22,120,120,36),14,secondary);
    fieldFrame(c,fieldBox(w-138,120,74,36),editing.controls.at(Field::lead));
    c.label(L"分钟",fieldBox(w-53,120,40,36),13,secondary);
    c.line(20,bodyY(176),w-20,bodyY(176),line);
    c.circle(27,bodyY(203),5,yellow,true);
    c.label(L"前一天标黄",fieldBox(44,185,w-110,36),15,ink,true);
    addTarget(fieldBox(20,183,w-40,40),Action::yellow);
    toggle(c,w-40,bodyY(203),r.yellow,Action::yellow);
    c.label(L"开始提醒",fieldBox(22,233,120,36),14,secondary);
    drawClock(c,previousHour,previousMinute);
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
    c.line(20,bodyY(472),w-20,bodyY(472),line);
    c.circle(27,bodyY(495),5,secondary,true);
    c.label(L"登录 Windows 时自动启动",fieldBox(44,477,w-110,36),15,ink,true);
    addTarget(fieldBox(20,475,w-40,40),Action::autostart);
    toggle(c,w-40,bodyY(495),editing.autostart,Action::autostart);
    c.label(L"Nooklet  v" + wide(NOOKLET_VERSION),rect(21,h-55,w-224,40),12,secondary);
}

Reminders Window::readReminders() const {
    auto settings = editing.prefs;
    auto value = utf8(contents(editing.controls.at(Field::lead)));
    auto end = value.data()+value.size();
    auto result = std::from_chars(value.data(),end,settings.leadMinutes);
    if (result.ec != std::errc{} || result.ptr != end) throw Invalid("请填写提前提醒的分钟数");
    if (settings.yellow || (clockValue(editing.controls.at(previousHour)) >= 0 &&
                            clockValue(editing.controls.at(previousMinute)) >= 0))
        settings.previousDayMinute = readClock(previousHour,previousMinute);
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
        if (editing.autostart != startsWithWindows) {
            setStartupEnabled(editing.autostart);
            startsWithWindows = editing.autostart;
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
    if (editing.autostart != startsWithWindows) {
        setStartupEnabled(editing.autostart);
        startsWithWindows = editing.autostart;
    }
}

void Window::commitForm() {
    auto& inputs = editing.controls;
    if (page == Page::edit) {
        auto task = editing.task;
        const auto text = contents(inputs.at(Field::title));
        auto first = text.find_first_not_of(L" \t\r\n　");
        if (first == std::wstring::npos) {
            SetFocus(inputs.at(Field::title));
            throw Invalid(task.meeting ? "请填写日程名称" : "请填写任务名称");
        }
        task.title = utf8(text.substr(first, text.find_last_not_of(L" \t\r\n　") - first + 1));
        task.created = readDate(inputs.at(Field::created)) + minutes{readClock(createdHour,createdMinute)};
        if (!task.meeting && editing.undated) task.due.reset();
        else task.due = readDate(inputs.at(Field::due)) + minutes{readClock(dueHour,dueMinute)};
        if (task.meeting) {
            const auto startDate = floor<days>(*task.due);
            auto endDate = readDate(inputs.at(Field::end));
            if (endDate < startDate) endDate = startDate;
            task.end = endDate + minutes{readClock(endHour,endMinute)};
        } else task.end.reset();
        auto progressText = contents(inputs.at(Field::progress));
        if (progressText != forEditor(task.progress)) task.progress = utf8(progressText);
        db.put(task);
        if (preview && task.due) preview->day = floor<days>(*task.due);
    } else if (page == Page::settings) {
        commitSettings();
    }
    choosePage(preview ? Page::calendar : Page::tasks);
}
} // namespace nooklet::win
