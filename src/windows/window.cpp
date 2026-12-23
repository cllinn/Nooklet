#include "windows/window.hpp"
#include <windowsx.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <filesystem>

namespace nooklet::win {
namespace {
constexpr UINT trayEvent = WM_APP + 7;
constexpr UINT_PTR clockTimer = 1, hideTimer = 2, undoTimer = 3, slideTimer = 4, selectionTimer = 5;
constexpr auto appName = L"Nooklet";
constexpr UINT openItem = 1, quitItem = 2, pinItem = 3;

void scheduleMinute(HWND hwnd) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    const auto delay = (60 - t.wSecond) * 1000 - t.wMilliseconds + 50;
    SetTimer(hwnd,clockTimer,delay,nullptr);
}

bool containsMouse(RECT area) {
    POINT pt{};
    return GetCursorPos(&pt) && PtInRect(&area,pt);
}

void openMailInbox(HWND parent) {
    const auto script = scriptPath(L"mail-inbox.py");
    if (!std::filesystem::is_regular_file(script)) throw Invalid("没有找到邮箱收件脚本，请检查 Nooklet 文件是否完整。");
    std::wstring python(32768, L'\0');
    const DWORD found = SearchPathW(nullptr,L"pythonw.exe",nullptr,static_cast<DWORD>(python.size()),python.data(),nullptr);
    if (!found || found >= python.size())
        throw Invalid("邮箱收件需要 Python 3.11 或更新版本，请安装含 Tkinter 的 Python 并加入 PATH。");
    const auto args = L"\"" + script.native() + L"\" gui";
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(parent,L"open",python.c_str(),args.c_str(),programDirectory().c_str(),SW_SHOWNORMAL)) <= 32)
        throw std::runtime_error("无法打开邮箱收件窗口");
}

LRESULT resizeBorder(POINT pt, const RECT& a, int size) {
    const bool left = pt.x < size, top = pt.y < size,
               right = pt.x >= a.right - size, bottom = pt.y >= a.bottom - size;
    if (top) return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
    if (bottom) return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
    return left ? HTLEFT : right ? HTRIGHT : HTCLIENT;
}
} // namespace

GraphicsSession::GraphicsSession() {
    INITCOMMONCONTROLSEX icc{sizeof(icc),ICC_DATE_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token,&input,nullptr) != Gdiplus::Ok)
        throw std::runtime_error("无法初始化绘图组件");
}
GraphicsSession::~GraphicsSession() { Gdiplus::GdiplusShutdown(token); }

Window::Window(const std::string& path)
    : className(instanceName(path)), db(path), place(restorePlacement(db.windowState())) {
    startsWithWindows = startupEnabled();
    const auto saved = db.selectionShortcut();
    if (!saved.empty()) selectionShortcut = parseShortcut(wide(saved));
}

HWND Window::create(bool tray) {
    useTray = tray;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(wc.hInstance,MAKEINTRESOURCEW(101));
    wc.hIconSm = static_cast<HICON>(LoadImageW(wc.hInstance,MAKEINTRESOURCEW(101),IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
    wc.lpszClassName = className.c_str();
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("无法注册 Nooklet 窗口");
    RECT b = place.box;
    auto window = CreateWindowExW(WS_EX_TOOLWINDOW,className.c_str(),appName,
        WS_POPUP | WS_THICKFRAME | WS_SYSMENU | WS_CLIPCHILDREN,
        b.left, b.top, width(b), height(b), nullptr, nullptr, wc.hInstance, this);
    if (!window) throw std::runtime_error("无法创建 Nooklet 窗口");
    initialize();
    return window;
}

void Window::initialize() {
    const int corners = 2; // DWMWCP_ROUND on Windows 11, ignored on Windows 10.
    DwmSetWindowAttribute(hwnd,33,&corners,sizeof(corners));
    MARGINS shadow{0,0,1,0};
    DwmExtendFrameIntoClientArea(hwnd,&shadow);
    RECT client{};
    GetClientRect(hwnd,&client);
    w = logical(width(client));
    h = logical(height(client));
    tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
        CW_USEDEFAULT, CW_USEDEFAULT, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    configureTips();
    reload();
    if (useTray) {
        taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        if (RegisterHotKey(hwnd,1,selectionShortcut.modifiers | MOD_NOREPEAT,selectionShortcut.key)) selectionHotkeyId = 1;
        setTray(true);
        if (!selectionHotkeyId)
            selectionNotice(L"无法注册 " + formatShortcut(selectionShortcut) + L"。请在设置中更换划词快捷键。",NIIF_WARNING);
    }
    scheduleMinute(hwnd);
    placeWindow();
    if (useTray) show();
}

void Window::setTray(bool add) {
    trayData.cbSize = sizeof(trayData);
    trayData.uID = 1;
    trayData.hWnd = hwnd;
    trayData.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    trayData.uCallbackMessage = trayEvent;
    trayData.hIcon = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd,GCLP_HICONSM));
    updateTrayShortcut();
    if (add) {
        trayReady = Shell_NotifyIconW(NIM_ADD,&trayData) != FALSE;
        configureTips();
    }
    else if (trayReady) { Shell_NotifyIconW(NIM_DELETE,&trayData); trayReady = false; }
}

void Window::updateTrayShortcut() {
    const auto tip = selectionHotkeyId ? L"Nooklet · 划词加入待办  " + formatShortcut(selectionShortcut) :
                     L"Nooklet · 划词快捷键未生效";
    wcsncpy_s(trayData.szTip,tip.c_str(),_TRUNCATE);
    if (trayReady) {
        auto update = trayData;
        update.uFlags = NIF_TIP;
        Shell_NotifyIconW(NIM_MODIFY,&update);
    }
}

void Window::selectionNotice(const std::wstring& text, DWORD icon) const {
    auto notice = trayData;
    notice.uFlags = NIF_INFO;
    notice.dwInfoFlags = icon | NIIF_NOSOUND;
    wcscpy_s(notice.szInfoTitle,L"Nooklet · 划词加入待办");
    wcsncpy_s(notice.szInfo,text.c_str(),_TRUNCATE);
    if (!trayReady || !Shell_NotifyIconW(NIM_MODIFY,&notice)) {
        if (icon == NIIF_WARNING) MessageBoxW(hwnd,text.c_str(),appName,MB_ICONWARNING | MB_OK);
    }
}

void Window::notifyMeetings() {
    if (!trayReady) return;
    std::vector<Task*> pending;
    for (auto& task : tasks)
        if (meetingReminder(task,clock)) pending.push_back(&task);
    if (pending.empty()) return;

    // Windows can replace successive balloons on the same tray icon. Group simultaneous reminders.
    auto notice = trayData;
    notice.uFlags = NIF_INFO;
    notice.dwInfoFlags = NIIF_INFO;
    const auto title = pending.size() == 1 ?
        L"日程提醒 · " + std::to_wstring((*pending.front()->due-clock).count()) + L" 分钟后开始" :
        L"日程提醒 · " + std::to_wstring(pending.size()) + L" 个日程即将开始";
    std::wstring body;
    for (auto task : pending) {
        if (!body.empty()) body += L'\n';
        body += wide(formatTime(*task->due).substr(11)) + L"  " + wide(task->title);
        if (body.size() >= std::size(notice.szInfo)) {
            body.resize(std::size(notice.szInfo)-2);
            if (IS_HIGH_SURROGATE(body.back())) body.pop_back();
            body += L'…';
            break;
        }
    }
    wcscpy_s(notice.szInfoTitle,title.c_str());
    wcscpy_s(notice.szInfo,body.c_str());
    if (!Shell_NotifyIconW(NIM_MODIFY,&notice)) return;
    for (auto task : pending) {
        db.markMeetingNotified(*task);
        task->meetingNotified = true;
    }
}

void Window::tick() {
    scheduleMinute(hwnd);
    if (knownVersion != db.dataVersion()) reload();
    else {
        clock = now();
        notifyMeetings();
        if (IsWindowVisible(hwnd)) redraw();
    }
}

void Window::startSelection() {
    if (pendingSelection.valid()) return;
    const auto foreground = GetForegroundWindow();
    const auto capturedAt = std::time(nullptr);
    if (!SetTimer(hwnd,selectionTimer,100,nullptr))
        throw std::runtime_error("无法启动划词提取");
    try {
        pendingSelection = selectionTask(foreground,capturedAt);
    } catch (...) {
        KillTimer(hwnd,selectionTimer);
        throw;
    }
    selectionNotice(L"正在读取选区并分析待办…",NIIF_INFO);
}

void Window::finishSelection() {
    if (!pendingSelection.valid() || pendingSelection.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    KillTimer(hwnd,selectionTimer);
    Task task;
    try {
        task = db.put(pendingSelection.get());
    } catch (const std::exception& error) {
        selectionNotice(wide(error.what()),NIIF_WARNING);
        return;
    }
    selectionNotice(L"已加入待办  " + wide(task.title) + L"\n截止  " + wide(formatTime(*task.due)),NIIF_INFO);
    reload();
}

void Window::menu() {
    POINT p{};
    GetCursorPos(&p);
    auto popup = CreatePopupMenu();
    AppendMenuW(popup,MF_STRING,openItem,L"常显 Nooklet");
    AppendMenuW(popup,MF_STRING | (place.pinned ? MF_CHECKED : 0),pinItem,L"窗口置顶");
    AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
    AppendMenuW(popup,MF_STRING,quitItem,L"退出");
    SetForegroundWindow(hwnd);
    menuOpen = true;
    auto result = TrackPopupMenu(popup,TPM_RETURNCMD | TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,nullptr);
    DestroyMenu(popup);
    menuOpen = false;
    PostMessageW(hwnd,WM_NULL,0,0);
    if (result) SendMessageW(hwnd,WM_COMMAND,result,0);
    else trackFold();
}

void Window::openWidget() {
    cancelFold();
    const bool docked = place.edge != Edge::floating;
    if (docked && (slide.active() || folded) && IsWindowVisible(hwnd) && !IsIconic(hwnd)) {
        slide.detachOnOpen = true;
        startSlide(true);
        SetForegroundWindow(hwnd);
        return;
    }
    place.edge = Edge::floating;
    show();
    if (docked) savePlacement();
}

void Window::show() {
    folded = false;
    hot = {};
    reload();
    placeWindow();
    ShowWindow(hwnd,IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
    // The collapsed handle has an empty hit map. Publish the expanded
    // controls before returning to the mouse queue, even on a busy desktop.
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    trackFold();
}

void Window::fold() {
    if (slide.active() || folded || !canFold() || moving || menuOpen || handlingError ||
        place.edge == Edge::floating || !IsWindowVisible(hwnd) || GetCapture() == hwnd) return;
    hot = {};
    selected = 0;
    startSlide(false);
}

void DockSlide::clear() {
    if (previous) SelectObject(image,previous);
    if (bitmap) DeleteObject(bitmap);
    if (image) DeleteDC(image);
    image = nullptr;
    previous = nullptr;
    bitmap = nullptr;
}

void Window::startSlide(bool opening) {
    cancelFold();
    if (slide.active() && slide.opening == opening) return;
    BOOL effects = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&effects,0);
    if (!effects || !IsWindowVisible(hwnd) || !canFold() || place.edge == Edge::floating) {
        settleSlide(opening);
        return;
    }
    if (!slide.active()) {
        if (opening) {
            clock = now();
            if (knownVersion != db.dataVersion()) reload();
        }
        auto dest = GetDC(hwnd);
        slide.image = CreateCompatibleDC(dest);
        slide.bitmap = CreateCompatibleBitmap(dest,width(place.box),height(place.box));
        ReleaseDC(hwnd,dest);
        if (!slide.image || !slide.bitmap || !(slide.previous = SelectObject(slide.image,slide.bitmap))) {
            settleSlide(opening);
            return;
        }
        // Fixed-size content slides behind a moving clip. No per-frame text layout.
        const auto oldW = w, oldH = h;
        w = logical(width(place.box));
        h = logical(height(place.box));
        renderPanel(slide.image);
        w = oldW;
        h = oldH;
        targets.clear();
        slide.reveal = opening ? 0.0 : 1.0;
        configureTips();
    }
    slide.opening = opening;
    slide.from = slide.reveal;
    auto remaining = opening ? 1.0-slide.from : slide.from;
    slide.durationMs = std::max(65.0,remaining*(opening ? 210.0 : 230.0));
    slide.started = DockSlide::Clock::now();
    if (remaining <= 0 || !SetTimer(hwnd,slideTimer,USER_TIMER_MINIMUM,nullptr)) {
        settleSlide(opening);
        return;
    }
    placeWindow();
}

void Window::advanceSlide() {
    if (!slide.active()) return;
    const auto elapsed = std::chrono::duration<double,std::milli>(DockSlide::Clock::now()-slide.started);
    const auto t = elapsed.count()/slide.durationMs;
    if (t >= 1.0) {
        settleSlide(slide.opening);
        return;
    }
    slide.reveal = slide.from + ((slide.opening ? 1.0 : 0.0)-slide.from)*easeSlide(t);
    auto frame = slideBox(place.box,place.edge,place.dpi,slide.reveal);
    const auto end = slide.opening ? place.box : handleBox(place.box,place.edge,place.dpi);
    if (EqualRect(&frame,&end)) {
        settleSlide(slide.opening);
        return;
    }
    auto actual = windowBox();
    if (!EqualRect(&actual,&frame)) {
        placeWindow();
        UpdateWindow(hwnd);
    }
}

void Window::settleSlide(bool expanded) {
    KillTimer(hwnd,slideTimer);
    slide.clear();
    folded = !expanded;
    const bool detach = expanded && slide.detachOnOpen;
    if (detach) place.edge = Edge::floating;
    slide.detachOnOpen = false;
    placeWindow();
    configureTips();
    UpdateWindow(hwnd);
    if (expanded && containsMouse(windowBox())) {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
        trackingMouse = TrackMouseEvent(&track) != FALSE;
    }
    trackFold();
    if (detach) savePlacement();
}

void Window::renderSlide(HDC dc) {
    RECT area{};
    GetClientRect(hwnd,&area);
    const int cx = width(area), cy = height(area);
    const auto hiddenX = width(place.box)-cx, hiddenY = height(place.box)-cy;
    const bool top = place.edge == Edge::top;
    const int sourceX = top ? hiddenX/2 : place.edge == Edge::left ? hiddenX : 0;
    const int sourceY = top ? hiddenY : hiddenY/2;
    BitBlt(dc,0,0,cx,cy,slide.image,sourceX,sourceY,SRCCOPY);
    if (slide.reveal < 0.12) {
        Canvas canvas(dc,fonts,place.dpi);
        const int span = static_cast<int>(60*(1.0-easeSlide(slide.reveal/0.12)));
        if (!span) return;
        const auto grip = top ? rect((w-span)/2,3,span,4)
            : rect(place.edge == Edge::left ? 3 : w-7,(h-span)/2,4,span);
        canvas.round(grip,2,handleColor());
    }
}

void Window::cancelFold() {
    KillTimer(hwnd,hideTimer);
    foldPending = false;
}

void Window::trackFold() {
    if (folded || slide.active() || !canFold() || place.edge == Edge::floating || !IsWindowVisible(hwnd) || moving ||
        containsMouse(windowBox())) {
        cancelFold();
    } else if (!foldPending) {
        SetTimer(hwnd,hideTimer,550,nullptr);
        foldPending = true;
    }
}

RECT Window::windowBox() const {
    RECT box{};
    GetWindowRect(hwnd,&box);
    return box;
}

void Window::placeWindow() {
    auto b = place.box;
    if (slide.active()) b = slideBox(b,place.edge,place.dpi,slide.reveal);
    else if (folded) b = handleBox(b,place.edge,place.dpi);
    else if (inForm()) {
        const auto requiredW = std::max(width(b),unit(formWidth()));
        const auto requiredH = std::max(height(b),unit(formHeight()));
        b = fit(rect(b.left,b.top,requiredW,requiredH),workArea(b),place.edge);
    }
    adjusting = true;
    // A sizing frame enforces the OS minimum border width, even when
    // WM_GETMINMAXINFO asks for a smaller window. The handle has no resize grip.
    const auto style = GetWindowLongPtrW(hwnd,GWL_STYLE);
    const auto nextStyle = (folded || slide.active()) ? (style & ~WS_THICKFRAME) : (style | WS_THICKFRAME);
    const bool frameChanged = style != nextStyle;
    if (frameChanged) SetWindowLongPtrW(hwnd,GWL_STYLE,nextStyle);
    // A docked flyout must stay above the app underneath while it is in use.
    const bool top = place.pinned || place.edge != Edge::floating;
    const UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER | (frameChanged ? SWP_FRAMECHANGED : 0);
    SetWindowPos(hwnd,top ? HWND_TOPMOST : HWND_NOTOPMOST,b.left,b.top,width(b),height(b),
                 flags | (slide.active() ? SWP_NOZORDER | SWP_NOCOPYBITS : 0));
    adjusting = false;
    redraw();
}

void Window::savePlacement() {
    if (page == Page::calendar) return;
    db.saveWindowState(serialize(place));
}

void Window::moveEnd(RECT box) {
    if (adjusting || folded) return;
    const auto work = workArea(box);
    const bool dragged = box.left != moveStart.left || box.top != moveStart.top;
    if (!changedBySizing && dragged && page != Page::calendar)
        place.edge = detectEdge(box,work,unit(13));
    if (!changedBySizing && !dragged) {
        trackFold();
        return;
    }
    if (inForm()) {
        const auto old = place.box;
        if (!changedBySizing) box = rect(box.left,box.top,width(old),height(old));
    }
    place.box = fit(box,work,place.edge);
    placeWindow();
    savePlacement();
    trackFold();
}

void Window::resetGeometry() {
    if (moving || adjusting) return;
    if (slide.active()) settleSlide(slide.opening);
    place = restorePlacement(serialize(place));
    placeWindow();
    layoutFields();
    trackFold();
}

void Window::choosePage(Page next, const Task* t) {
    Task copy = t ? *t : draft(now());
    if (page == Page::settings && next == Page::archive) {
        settingsDraft = SettingsDraft{readReminders(),editing.original,readShortcutText(),editing.autostart};
    } else if (next != Page::settings) settingsDraft.reset();
    recent.reset();
    KillTimer(hwnd,undoTimer);
    SetFocus(hwnd);
    clearFields();
    if (page == Page::calendar || next == Page::calendar) {
        std::swap(place,preview->alternate);
        place = restorePlacement(serialize(place));
    }
    if (next == Page::tasks) preview.reset();
    page = next;
    hot = pressed = {};
    selected = 0;
    offset = wheelRemainder = 0;
    targets.clear();
    reload();
    if (inForm()) {
        editing.task = copy;
        editing.undated = !copy.due;
        editing.prefs = editing.original = prefs;
        editing.shortcutText = formatShortcut(selectionShortcut);
        editing.autostart = startsWithWindows;
        if (next == Page::settings && settingsDraft) {
            editing.prefs = settingsDraft->prefs;
            editing.original = settingsDraft->original;
            editing.shortcutText = settingsDraft->shortcutText;
            editing.autostart = settingsDraft->autostart;
            settingsDraft.reset();
        }
    }
    placeWindow();
    configureTips();
    makeFields();
    trackFold();
    redraw();
}

void Window::reload() {
    knownVersion = db.dataVersion();
    clock = now();
    prefs = db.reminders();
    tasks = db.list();
    notifyMeetings();
    layoutWidth = -1;
    spans.clear();
    titles.clear();
    if (page == Page::archive) archived = db.list(View::archive);
    else archived.clear();
    redraw();
}

void Window::configureTips() {
    if (!tooltip) return;
    TOOLINFOW info{sizeof(info)};
    info.hwnd = hwnd;
    info.uFlags = TTF_SUBCLASS;
    for (UINT_PTR i = 1; i <= 5; ++i) {
        info.uId = i;
        SendMessageW(tooltip,TTM_DELTOOLW,0,reinterpret_cast<LPARAM>(&info));
    }
    if (folded || slide.active()) return;
    auto add = [&](UINT_PTR id, int center, const wchar_t* label) {
        info.uId = id;
        info.rect = rect(unit(center-15),unit(13),unit(30),unit(30));
        info.lpszText = const_cast<LPWSTR>(label);
        SendMessageW(tooltip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&info));
    };
    add(1,w-28,trayReady ? L"收起到系统托盘" : L"关闭");
    if (page == Page::tasks) {
        add(2,w-61,L"设置与归档  Ctrl + ,");
        add(3,w-94,place.pinned ? L"取消置顶  Ctrl + P" : L"窗口置顶  Ctrl + P");
        add(5,w-127,L"日历预览  Ctrl + M");
    } else add(4,27,L"返回  Esc");
}

void Window::toast(const Task& task) {
    recent = task;
    SetTimer(hwnd,undoTimer,4000,nullptr);
}

void Window::changeTask(Task t, bool complete) {
    if (complete) finish(t,now());
    else reopen(t);
    t = db.put(t);
    if (complete) toast(t);
    else recent.reset();
    selected = 0;
    hot = {};
    reload();
}

void Window::action(Target target) {
    auto& t = editing.task;
    switch (target.action) {
    case Action::add: choosePage(Page::edit); break;
    case Action::calendar: openCalendar(); break;
    case Action::prevMonth: changeMonth(-1); break;
    case Action::nextMonth: changeMonth(1); break;
    case Action::today: selectDay(std::chrono::floor<std::chrono::days>(now())); break;
    case Action::pickDay: selectDay(std::chrono::local_days{std::chrono::days{target.id}}); break;
    case Action::settings: choosePage(Page::settings); break;
    case Action::archive: choosePage(Page::archive); break;
    case Action::mailInbox: openMailInbox(hwnd); break;
    case Action::back:
    case Action::cancel:
        choosePage(page == Page::archive ? Page::settings :
                   page == Page::edit && preview ? Page::calendar : Page::tasks);
        break;
    case Action::close:
        if (page == Page::calendar) action({Action::back});
        else SendMessageW(hwnd,WM_CLOSE,0,0);
        break;
    case Action::exitApp: DestroyWindow(hwnd); break;
    case Action::pin:
        place.pinned = !place.pinned;
        placeWindow();
        configureTips();
        savePlacement();
        break;
    case Action::row:
    case Action::restore:
    case Action::done: {
        const auto& rows = page == Page::archive ? archived : tasks;
        auto it = std::find_if(rows.begin(),rows.end(),[&](const auto& item) { return item.id == target.id; });
        if (it == rows.end()) break;
        if (target.action == Action::row) {
            if (page != Page::archive) choosePage(Page::edit,&*it);
            else {
                const auto info = L"#" + std::to_wstring(it->id) + L"  " + wide(it->title)
                    + L"\n\n负责人    " + (it->owner == Owner::ai ? L"AI" : L"用户")
                    + L"\n创建于    " + wide(formatTime(it->created))
                    + (it->meeting ? L"\n开始于    " : L"\n截止于    ") + (it->due ? wide(formatTime(*it->due)) : L"长期")
                    + (it->meeting && it->end ? L"\n结束于    " + wide(formatTime(*it->end)) : L"")
                    + L"\n完成于    " + wide(formatTime(*it->completed))
                    + (it->progress.empty() ? L"" : L"\n\n" + wide(it->progress));
                menuOpen = true;
                MessageBoxW(hwnd,info.c_str(),it->meeting ? L"已归档日程" : L"已归档任务",MB_OK);
                menuOpen = false;
            }
        } else changeTask(*it,target.action == Action::done);
        break;
    }
    case Action::undo: if (recent) changeTask(*recent,false); break;
    case Action::save: commitForm(); break;
    case Action::taskType:
    case Action::meetingType:
        t.meeting = target.action == Action::meetingType;
        layoutFields();
        break;
    case Action::earlier:
    case Action::later: stepClock(static_cast<Field>(target.id),target.action == Action::later ? 1 : -1); break;
    case Action::undated: editing.undated = !editing.undated; layoutFields(); break;
    case Action::mute: t.muted = !t.muted; break;
    case Action::user: t.owner = Owner::user; break;
    case Action::ai: t.owner = Owner::ai; break;
    case Action::todo: t.state = State::todo; break;
    case Action::doing: t.state = State::doing; break;
    case Action::red: editing.prefs.red = !editing.prefs.red; layoutFields(); break;
    case Action::yellow: editing.prefs.yellow = !editing.prefs.yellow; layoutFields(); break;
    case Action::autostart: editing.autostart = !editing.autostart; break;
    default: break;
    }
    if (IsWindow(hwnd)) redraw();
}

void Window::scroll(int diff) {
    if (inForm() || folded || slide.active()) return;
    offset = std::clamp(offset + diff,0,maxOffset);
    hot = {};
    selected = 0;
    redraw();
}

void Window::redraw() { if (hwnd) InvalidateRect(hwnd,nullptr,FALSE); }

POINT Window::logicalPoint(LPARAM lp) const {
    return {logical(GET_X_LPARAM(lp)),logical(GET_Y_LPARAM(lp))};
}

void Window::pointerMove(POINT point) {
    if (folded || slide.active()) {
        startSlide(true);
        return;
    }
    if (!trackingMouse) {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
        trackingMouse = TrackMouseEvent(&track) != FALSE;
    }
    cursor = point;
    if (trackingThumb) {
        const auto delta = MulDiv(cursor.y-dragY,maxOffset,std::max(1,viewH-thumbH));
        offset = std::clamp(dragOffset+delta,0,maxOffset);
        redraw();
        return;
    }
    if (foldPending) cancelFold();
    auto target = hit(point);
    if (target != hot || selected != 0) {
        selected = 0;
        hot = target;
        redraw();
    }
}

void Window::showError(const std::exception& e) {
    if (handlingError) return;
    handlingError = true;
    std::wstring message;
    try { message = wide(e.what()); } catch (...) { message = L"出现意外错误，请重新打开 Nooklet。"; }
    MessageBoxW(hwnd,message.c_str(),appName,MB_ICONWARNING | MB_OK);
    handlingError = false;
    trackFold();
}

bool Window::accelerators(const MSG& msg) try {
    if (msg.message == WM_MOUSEWHEEL && inForm() && IsChild(hwnd,msg.hwnd))
        return rollClock(msg.wParam,msg.lParam);
    if (msg.message != WM_KEYDOWN || folded || slide.active()) return false;
    const auto key = msg.wParam;
    const bool controlDown = GetKeyState(VK_CONTROL) < 0;
    if (inForm()) {
        const auto field = static_cast<Field>(GetDlgCtrlID(msg.hwnd));
        if (field >= Field::createdHour && field <= Field::previousMinute && (key == VK_UP || key == VK_DOWN)) {
            stepClock(field,key == VK_UP ? -1 : 1);
        } else if (key == VK_TAB) {
            auto next = GetNextDlgTabItem(hwnd,GetFocus(),GetKeyState(VK_SHIFT) < 0);
            if (next) SetFocus(next);
        } else if (key == VK_ESCAPE) action({Action::cancel});
        else if (key == VK_RETURN && (controlDown || GetDlgCtrlID(msg.hwnd) != Field::progress))
            action({Action::save});
        else return false;
    } else if (page == Page::calendar) {
        if (key == VK_ESCAPE || (controlDown && key == 'M')) action({Action::back});
        else if (key == VK_HOME) action({Action::today});
        else if (key == VK_PRIOR || key == VK_NEXT) changeMonth(key == VK_PRIOR ? -1 : 1);
        else if (key == VK_LEFT || key == VK_RIGHT || key == VK_UP || key == VK_DOWN)
            selectDay(preview->day + std::chrono::days{key == VK_LEFT ? -1 : key == VK_RIGHT ? 1 : key == VK_UP ? -7 : 7});
        else return false;
    } else if (key == VK_ESCAPE && page == Page::archive) action({Action::back});
    else if (controlDown && key == 'M' && page == Page::tasks) action({Action::calendar});
    else if (controlDown && key == 'N') action({Action::add});
    else if (controlDown && key == 'P') action({Action::pin});
    else if (controlDown && key == VK_OEM_COMMA) action({Action::settings});
    else if (controlDown && key == 'Z' && recent) action({Action::undo});
    else if (key == VK_DOWN || key == VK_UP) select(key == VK_DOWN ? 1 : -1);
    else if (key == VK_NEXT || key == VK_PRIOR) scroll(key == VK_NEXT ? viewH : -viewH);
    else if (selected && key == VK_RETURN) action({Action::row,selected});
    else if (selected && key == VK_SPACE) action({page == Page::archive ? Action::restore : Action::done,selected});
    else return false;
    return true;
} catch (const std::exception& e) { showError(e); return true; }

LRESULT CALLBACK Window::proc(HWND handle, UINT message, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<Window*>(GetWindowLongPtrW(handle,GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->hwnd = handle;
        SetWindowLongPtrW(handle,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
    }
    if (self) {
        try { return self->event(message,wp,lp); }
        catch (const std::exception& e) { self->showError(e); return 0; }
    }
    return DefWindowProcW(handle,message,wp,lp);
}

LRESULT Window::event(UINT msg, WPARAM wp, LPARAM lp) {
    if (taskbarCreated && msg == taskbarCreated && useTray) { setTray(true); reload(); return 0; }
    switch (msg) {
    case WM_NCCALCSIZE: return 0;
    case WM_NCACTIVATE: return DefWindowProcW(hwnd,msg,wp,-1);
    case WM_NCHITTEST: {
        if (folded || slide.active()) return HTCLIENT;
        POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd,&pt);
        RECT client{};
        GetClientRect(hwnd,&client);
        auto edge = resizeBorder(pt,client,unit(5));
        if (edge != HTCLIENT) return edge;
        POINT logicalPt{logical(pt.x),logical(pt.y)};
        return logicalPt.y < 51 && hit(logicalPt).action == Action::none ? HTCAPTION : HTCLIENT;
    }
    case WM_NCLBUTTONDBLCLK: return 0;
    case WM_NCMOUSEMOVE: {
        if (!folded && canFold() && place.edge != Edge::floating) {
            TRACKMOUSEEVENT track{sizeof(track),TME_NONCLIENT | TME_LEAVE,hwnd,0};
            TrackMouseEvent(&track);
            trackFold();
        }
        break;
    }
    case WM_NCMOUSELEAVE: trackFold(); break;
    case WM_GETMINMAXINFO: {
        auto mm = reinterpret_cast<MINMAXINFO*>(lp);
        if (folded || slide.active()) mm->ptMinTrackSize = {1,1};
        else if (page == Page::calendar) {
            const auto area = workArea(place.box);
            mm->ptMinTrackSize = {std::min(width(area),unit(820)),std::min(height(area),unit(540))};
        } else if (inForm()) {
            const auto area = workArea(place.box);
            mm->ptMinTrackSize = {std::min(width(area),unit(formWidth())),std::min(height(area),unit(formHeight()))};
        } else mm->ptMinTrackSize = {unit(minWidth),unit(minHeight)};
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PRINTCLIENT: paint(reinterpret_cast<HDC>(wp)); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto target = BeginPaint(hwnd,&ps);
        RECT b{};
        GetClientRect(hwnd,&b);
        auto dc = CreateCompatibleDC(target);
        auto image = CreateCompatibleBitmap(target,width(b),height(b));
        auto old = SelectObject(dc,image);
        paint(dc);
        BitBlt(target,0,0,width(b),height(b),dc,0,0,SRCCOPY);
        SelectObject(dc,old);
        DeleteObject(image);
        DeleteDC(dc);
        EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            w = logical(LOWORD(lp)); h = logical(HIWORD(lp));
            if (!slide.active()) {
                layoutFields();
                configureTips();
            }
            redraw();
        }
        return 0;
    case WM_ENTERSIZEMOVE:
        if (slide.active()) settleSlide(true);
        cancelFold();
        moveStart = windowBox();
        moving = true;
        changedBySizing = false;
        return 0;
    case WM_SIZING: changedBySizing = true; break;
    case WM_EXITSIZEMOVE: moving = false; moveEnd(windowBox()); return 0;
    case WM_DPICHANGED: {
        if (adjusting) break;
        if (slide.active()) settleSlide(slide.opening);
        auto suggested = *reinterpret_cast<RECT*>(lp);
        const auto newDpi = static_cast<unsigned>(HIWORD(wp));
        if (folded || inForm()) {
            place.box = rect(suggested.left,suggested.top,
                             MulDiv(width(place.box),newDpi,place.dpi),MulDiv(height(place.box),newDpi,place.dpi));
        } else place.box = suggested;
        place.dpi = newDpi;
        placeWindow();
        layoutFields();
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (wp == SPI_SETWORKAREA) resetGeometry();
        break;
    case WM_DISPLAYCHANGE: resetGeometry(); break;
    case WM_LBUTTONDOWN: {
        if (slide.active() || folded) { settleSlide(true); return 0; }
        if (GetUpdateRect(hwnd,nullptr,FALSE)) UpdateWindow(hwnd);
        auto pt = logicalPoint(lp);
        pressed = hit(pt);
        if (pressed.action == Action::scrollbar) {
            trackingThumb = true;
            dragY = pt.y;
            dragOffset = offset;
        }
        if (pressed.action != Action::none) SetCapture(hwnd);
        return 0;
    }
    case WM_LBUTTONUP: {
        auto current = hit(logicalPoint(lp));
        const bool trigger = current == pressed;
        if (GetCapture() == hwnd) ReleaseCapture();
        pressed = {};
        if (trigger) action(current);
        trackFold();
        return 0;
    }
    case WM_CAPTURECHANGED: trackingThumb = false; pressed = {}; return 0;
    case WM_MOUSEMOVE: pointerMove(logicalPoint(lp)); return 0;
    case WM_MOUSELEAVE:
        trackingMouse = false;
        hot = {};
        redraw();
        trackFold();
        return 0;
    case WM_MOUSEWHEEL:
        if (inForm()) { rollClock(wp,lp); return 0; }
        wheelRemainder += GET_WHEEL_DELTA_WPARAM(wp);
        if (auto steps = wheelRemainder / WHEEL_DELTA) {
            scroll(-steps * 56);
            wheelRemainder %= WHEEL_DELTA;
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (folded || hot.action != Action::none)) {
            SetCursor(LoadCursorW(nullptr,IDC_HAND));
            return TRUE;
        }
        break;
    case WM_CONTEXTMENU:
        if (reinterpret_cast<HWND>(wp) == hwnd && useTray) { menu(); return 0; }
        break;
    case WM_COMMAND:
        if (!lp) {
            if (LOWORD(wp) == openItem) openWidget();
            else if (LOWORD(wp) == quitItem) action({Action::exitApp});
            else if (LOWORD(wp) == pinItem) action({Action::pin});
            return 0;
        }
        if (HIWORD(wp) == EN_CHANGE && LOWORD(wp) >= Field::createdHour) redraw();
        if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) redraw();
        break;
    case WM_CTLCOLOREDIT: {
        auto dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc,color::ink);
        SetBkColor(dc,color::paper);
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    }
    case WM_TIMECHANGE:
    case WM_POWERBROADCAST:
        tick();
        return TRUE;
    case WM_TIMER:
        if (wp == slideTimer) advanceSlide();
        else if (wp == selectionTimer) finishSelection();
        else if (wp == clockTimer) tick();
        else if (wp == hideTimer && foldPending) {
            cancelFold();
            if (!containsMouse(windowBox())) fold();
        } else if (wp == undoTimer) {
            KillTimer(hwnd,undoTimer);
            recent.reset();
            redraw();
        }
        return 0;
    case WM_HOTKEY:
        if (selectionHotkeyId && wp == static_cast<WPARAM>(selectionHotkeyId)) startSelection();
        return 0;
    case refreshMessage: reload(); return 0;
    case showMessage: openWidget(); return 0;
    case trayEvent:
        if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK || lp == NIN_BALLOONUSERCLICK) openWidget();
        else if (lp == WM_RBUTTONUP) menu();
        return 0;
    case WM_CLOSE:
        if (slide.active()) settleSlide(true);
        cancelFold();
        if (trayReady) ShowWindow(hwnd,SW_HIDE);
        else DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd,slideTimer);
        KillTimer(hwnd,selectionTimer);
        if (selectionHotkeyId) UnregisterHotKey(hwnd,selectionHotkeyId);
        slide.clear();
        if (tooltip) DestroyWindow(tooltip);
        tooltip = nullptr;
        setTray(false);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
} // namespace nooklet::win
