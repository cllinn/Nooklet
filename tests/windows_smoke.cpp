#include "windows/geometry.hpp"
#include "windows/platform.hpp"
#include "windows/paint.hpp"
#include "storage/store.hpp"
#include "check.hpp"
#include <psapi.h>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

// Opt-in test. Runs only the supplied build with its own data folder, never
// moves the real mouse, and sends messages only to the test process's HWND.
using namespace nooklet::win;
namespace fs = std::filesystem;
namespace {
struct Child {
    PROCESS_INFORMATION info{};
    explicit Child(const fs::path& image, std::wstring args = L"") {
        STARTUPINFOW si{sizeof(si)};
        auto line = L"\"" + image.native() + L"\" " + args;
        CHECK(CreateProcessW(image.c_str(),line.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                             nullptr,nullptr,&si,&info));
        CloseHandle(info.hThread);
    }
    ~Child() { CloseHandle(info.hProcess); }
    int wait() const {
        CHECK(WaitForSingleObject(info.hProcess,15000) == WAIT_OBJECT_0);
        DWORD code{};
        CHECK(GetExitCodeProcess(info.hProcess,&code));
        if (code != 0) std::cerr << "Exit code 0x" << std::hex << code << std::dec << '\n';
        return static_cast<int>(code);
    }
    double cpuSeconds() const {
        FILETIME create{}, exit{}, kernel{}, user{};
        CHECK(GetProcessTimes(info.hProcess,&create,&exit,&kernel,&user));
        auto ticks = [](FILETIME t) {
            return (static_cast<unsigned long long>(t.dwHighDateTime) << 32) + t.dwLowDateTime;
        };
        return (ticks(kernel)+ticks(user))/10000000.0;
    }
};

template<class F> void until(F test, const char* why, int tries = 150) {
    while (tries--) {
        if (test()) return;
        Sleep(25);
    }
    throw std::runtime_error(why);
}

RECT bounds(HWND hwnd) {
    RECT result{};
    CHECK(GetWindowRect(hwnd,&result));
    return result;
}

bool above(HWND window, HWND other) {
    for (HWND next = GetWindow(other,GW_HWNDPREV); next; next = GetWindow(next,GW_HWNDPREV))
        if (next == window) return true;
    return false;
}

void checkFocusLoss(HWND hwnd) {
    const auto original = bounds(hwnd);
    // Exercise a normal non-topmost peer, without importing or clicking any
    // windows outside the test. Its edit field must keep keyboard focus.
    HWND peer = CreateWindowExW(WS_EX_TOOLWINDOW,L"EDIT",L"Nooklet focus test",
        WS_POPUP | WS_BORDER,original.left-50,original.top+50,
        width(original),height(original)/2,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    CHECK(peer);
    struct Cleanup {
        HWND window;
        ~Cleanup() { DestroyWindow(window); }
    } cleanup{peer};
    ShowWindow(peer,SW_SHOW);
    SetActiveWindow(peer);
    SetFocus(peer);
    CHECK(SetWindowPos(peer,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW));
    SendMessageW(hwnd,WM_ACTIVATE,WA_INACTIVE,reinterpret_cast<LPARAM>(peer));
    SendMessageW(hwnd,WM_MOUSELEAVE,0,0);
    Sleep(850);
    const auto after = bounds(hwnd);
    CHECK(IsWindowVisible(hwnd) && !IsIconic(hwnd));
    CHECK(EqualRect(&original,&after));
    CHECK(GetFocus() == peer);
    std::cout << "After deactivation: visible, unchanged bounds, peer has focus, "
              << "above peer=" << above(hwnd,peer) << std::endl;
    CHECK(above(hwnd,peer));
    CHECK(GetWindowLongPtrW(hwnd,GWL_EXSTYLE) & WS_EX_TOPMOST);
}

COLORREF sample(HWND hwnd, int x, int y) {
    HDC dc = GetDC(hwnd);
    auto current = bounds(hwnd);
    auto off = CreateCompatibleDC(dc);
    auto bmp = CreateCompatibleBitmap(dc,width(current),height(current));
    auto old = SelectObject(off,bmp);
    CHECK(PrintWindow(hwnd,off,PW_CLIENTONLY));
    auto value = GetPixel(off,x,y);
    SelectObject(off,old);
    DeleteObject(bmp);
    DeleteDC(off);
    ReleaseDC(hwnd,dc);
    return value;
}

void checkTrayOpen(HWND hwnd, RECT full, bool doubleClick) {
    SendMessageW(hwnd,WM_CLOSE,0,0);
    CHECK(!IsWindowVisible(hwnd));
    SendMessageW(hwnd,WM_APP+7,1,WM_LBUTTONUP);
    if (doubleClick) {
        SendMessageW(hwnd,WM_APP+7,1,WM_LBUTTONDBLCLK);
        SendMessageW(hwnd,WM_APP+7,1,WM_LBUTTONUP);
    }
    CHECK(IsWindowVisible(hwnd));
    SendMessageW(hwnd,WM_ACTIVATE,WA_INACTIVE,0);
    SendMessageW(hwnd,WM_MOUSELEAVE,0,0);
    Sleep(1050);
    const auto after = bounds(hwnd);
    std::cout << (doubleClick ? "Tray double click" : "Tray single click")
              << ", deactivate and leave: " << width(full) << "x" << height(full)
              << " -> " << width(after) << "x" << height(after)
              << ", visible=" << IsWindowVisible(hwnd) << ", iconic=" << IsIconic(hwnd) << std::endl;
    CHECK(IsWindowVisible(hwnd) && !IsIconic(hwnd));
    CHECK(width(after) == width(full) && height(after) == height(full));
}

void checkSlide(HWND hwnd, RECT full, Edge edge, unsigned dpi, bool opening) {
    BOOL effects = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&effects,0);
    const auto tab = handleBox(full,edge,dpi);
    auto last = opening ? tab : full;
    auto destination = opening ? full : tab;
    auto start = GetTickCount64();
    unsigned frames = 0;
    do {
        auto frame = bounds(hwnd);
        CHECK(frame.left >= full.left && frame.right <= full.right);
        CHECK(frame.top >= full.top && frame.bottom <= full.bottom);
        CHECK(opening ? width(frame) >= width(last) : width(frame) <= width(last));
        CHECK(opening ? height(frame) >= height(last) : height(frame) <= height(last));
        if (EqualRect(&frame,&destination)) {
            std::cout << (opening ? "Reveal" : "Fold") << " edge " << static_cast<int>(edge)
                      << ": " << frames << " intermediate sizes in " << GetTickCount64()-start << "ms" << std::endl;
            if (effects) CHECK(frames >= 3);
            return;
        }
        if (!EqualRect(&frame,&last)) ++frames;
        last = frame;
        Sleep(5);
    } while (GetTickCount64()-start < 2300);
    throw std::runtime_error("Slide did not reach the requested bounds");
}

void run(const fs::path& dir, int idleSeconds) {
    const auto cli = dir/L"nooklet.exe", desktop = dir/L"NookletDesktop.exe";
    const auto className = instanceName(databasePath());
    Child app(desktop);
    HWND hwnd{};
    until([&] {
        hwnd = FindWindowW(className.c_str(),nullptr);
        return hwnd && IsWindowVisible(hwnd);
    }, "No visible desktop window", 600);
    DWORD pid{};
    GetWindowThreadProcessId(hwnd,&pid);
    CHECK(pid == app.info.dwProcessId);
    struct Exit {
        HWND& hwnd;
        Child& app;
        ~Exit() {
            if (hwnd && IsWindow(hwnd)) {
                PostMessageW(hwnd,WM_COMMAND,2,0);
                WaitForSingleObject(app.info.hProcess,3000);
            }
        }
    } cleanup{hwnd,app};
    const auto d = GetDpiForWindow(hwnd);
    auto scale = [d](int n) { return px(n,d); };
    auto b = bounds(hwnd);
    auto area = workArea(b);
    CHECK(width(b) == scale(362));
    CHECK(height(b) == scale(448));
    const int bgX = scale(18), bgY = scale(116);
    CHECK(sample(hwnd,bgX,bgY) == color::paper);
    CHECK(Child(cli,L"add smoke --due 2020-03-01T12:30").wait() == 0);
    until([&] { return sample(hwnd,bgX,bgY) == color::blush; },"CLI change did not turn row red");
    CHECK(Child(cli,L"done 1").wait() == 0);
    until([&] { return sample(hwnd,bgX,bgY) == color::paper; },"CLI completion did not remove row");
    CHECK(Child(cli,L"restore 1").wait() == 0);
    until([&] { return sample(hwnd,bgX,bgY) == color::blush; },"CLI restore not delivered");
    auto move = [&](RECT target, bool resize = false) {
        SendMessageW(hwnd,WM_ENTERSIZEMOVE,0,0);
        if (resize) SendMessageW(hwnd,WM_SIZING,WMSZ_BOTTOMRIGHT,reinterpret_cast<LPARAM>(&target));
        CHECK(SetWindowPos(hwnd,nullptr,target.left,target.top,width(target),height(target),
                           SWP_NOZORDER|SWP_NOACTIVATE));
        SendMessageW(hwnd,WM_EXITSIZEMOVE,0,0);
    };
    auto mouse = [&](int x,int y) {
        SendMessageW(hwnd,WM_MOUSEMOVE,0,MAKELPARAM(scale(x),scale(y)));
    };
    auto click = [&](int x,int y) {
        mouse(x,y);
        auto pt = MAKELPARAM(scale(x),scale(y));
        SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,pt);
        SendMessageW(hwnd,WM_LBUTTONUP,0,pt);
    };
    click(80,448-35);
    until([&] { return GetDlgItem(hwnd,101) != nullptr; },"Missing editor for focus check");
    SendMessageW(GetDlgItem(hwnd,101),WM_SETTEXT,0,reinterpret_cast<LPARAM>(L"Focus test"));
    click(dip(width(bounds(hwnd)),d)-60,dip(height(bounds(hwnd)),d)-35);
    until([&] { return GetDlgItem(hwnd,101) == nullptr; },"Focus fixture save failed");
    checkFocusLoss(hwnd);
    const auto w = scale(320), h = scale(306);
    move(rect(area.left+scale(80),area.top+scale(60),w,h),true);
    CHECK(width(bounds(hwnd)) == w && height(bounds(hwnd)) == h);
    auto point = bounds(hwnd);
    CHECK(SendMessageW(hwnd,WM_NCHITTEST,0,MAKELPARAM(point.left+scale(130),point.top+scale(22))) == HTCAPTION);
    CHECK(SendMessageW(hwnd,WM_NCHITTEST,0,MAKELPARAM(point.right-2,point.bottom-2)) == HTBOTTOMRIGHT);
    for (auto edge : {Edge::left, Edge::right, Edge::top}) {
        POINT cursor{};
        GetCursorPos(&cursor);
        bool top = edge == Edge::top;
        int x = edge == Edge::left ? area.left : area.right-w;
        int y = area.top;
        if (top) x = cursor.x < (area.left+area.right)/2 ? area.right-w-scale(30) : area.left+scale(30);
        else y = cursor.y < (area.top+area.bottom)/2 ? area.bottom-h-scale(20) : area.top+scale(20);
        RECT target = rect(x,y,w,h);
        move(target);
        checkSlide(hwnd,target,edge,d,false);
        auto folded = bounds(hwnd);
        auto expected = handleBox(target,edge,d);
        CHECK(EqualRect(&folded,&expected));
        CHECK(sample(hwnd,width(folded)/2,height(folded)/2) == color::red);
        checkTrayOpen(hwnd,target,edge != Edge::right);
        checkFocusLoss(hwnd);
        move(rect(area.left+scale(80),area.top+scale(60),w,h));
        move(target);
        until([&] { auto r = bounds(hwnd); return EqualRect(&r,&expected); },"Redocking did not fold");
        mouse(4,4);
        checkSlide(hwnd,target,edge,d,true);
        auto expanded = bounds(hwnd);
        CHECK(EqualRect(&target,&expanded));
        // Do not yield between expansion and the click. A deferred paint
        // used to leave the handle's empty hit map active here.
        click(70,306-35);
        until([&] { return GetDlgItem(hwnd,101) != nullptr; },"No editor immediately after expansion");
        if (top) Sleep(800);
        CHECK(height(bounds(hwnd)) >= std::min(height(area),scale(507)));
        click(27,28);
        until([&] { return GetDlgItem(hwnd,101) == nullptr; },"Editor did not close");
        BOOL effects = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&effects,0);
        if (effects) {
            // Re-enter or use the tray while a fold is in flight.
            SendMessageW(hwnd,WM_MOUSELEAVE,0,0);
            until([&] {
                const auto current = bounds(hwnd);
                const int distance = top ? height(current) : width(current);
                const int full = top ? h : w;
                return distance < full*9/10 && distance > full/5;
            },"No intermediate fold to interrupt");
            if (edge == Edge::right) {
                mouse(4,4);
            } else {
                SendMessageW(hwnd,WM_APP+7,1,WM_LBUTTONUP);
                SendMessageW(hwnd,WM_APP+7,1,WM_LBUTTONDBLCLK);
                SendMessageW(hwnd,WM_APP+7,1,WM_LBUTTONUP);
            }
            until([&] { auto r = bounds(hwnd); return EqualRect(&r,&target); },"Interrupted slide did not reopen");
            if (edge != Edge::right) {
                // A click on the title bar that doesn't move must not re-enable docking.
                move(target);
                SendMessageW(hwnd,WM_MOUSELEAVE,0,0);
                Sleep(900);
                auto r = bounds(hwnd);
                CHECK(EqualRect(&r,&target));
            }
            std::cout << "Interrupted fold reopened on edge " << static_cast<int>(edge) << std::endl;
        }
        move(rect(area.left+scale(80),area.top+scale(60),w,h));
    }
    std::cout << "Passed CLI refresh, three dock edges, hover, resizing and edit hold.\n";
    SendMessageW(hwnd,WM_CLOSE,0,0);
    until([&] { return !IsWindowVisible(hwnd); },"Close to tray failed");
    CHECK(IsWindow(hwnd));
    {
        nooklet::Store db(databasePath());
        auto meeting = nooklet::draft(nooklet::now());
        meeting.title = "Nooklet 系统通知测试";
        meeting.meeting = true;
        meeting.due = meeting.created + std::chrono::minutes{30};
        meeting = db.put(meeting);
        SendMessageW(hwnd,WM_TIMER,1,0);
        CHECK(db.get(meeting.id).meetingNotified);
        CHECK(!IsWindowVisible(hwnd));
        std::cout << "Windows accepted the meeting notification while hidden.\n";
    }
    CHECK(Child(desktop).wait() == 0);
    until([&] { return IsWindowVisible(hwnd); },"Single-instance restore failed");
    SendMessageW(hwnd,WM_CLOSE,0,0);
    SendMessageW(hwnd,WM_APP+7,1,WM_LBUTTONUP);
    CHECK(IsWindowVisible(hwnd));
    CHECK(GetDpiForWindow(hwnd) == d);
    Sleep(450);
    double cpu = app.cpuSeconds();
    auto start = std::chrono::steady_clock::now();
    Sleep(idleSeconds*1000);
    PROCESS_MEMORY_COUNTERS_EX stats{};
    CHECK(GetProcessMemoryInfo(app.info.hProcess,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&stats),sizeof(stats)));
    const auto wall = std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    std::cout << "Idle " << wall << " s, CPU time " << (app.cpuSeconds()-cpu) << " s, working set "
              << stats.WorkingSetSize / 1048576.0 << " MiB, private commit "
              << stats.PrivateUsage / 1048576.0 << " MiB, DPI " << d << ".\n";
    auto last = bounds(hwnd);
    SendMessageW(hwnd,WM_COMMAND,2,0);
    CHECK(app.wait() == 0);
    hwnd = nullptr;
    Child again(desktop);
    HWND restored{};
    until([&] {
        restored = FindWindowW(className.c_str(),nullptr);
        return restored && IsWindowVisible(restored);
    },"Restart failed",600);
    auto saved = bounds(restored);
    SendMessageW(restored,WM_COMMAND,2,0);
    CHECK(again.wait() == 0);
    CHECK(EqualRect(&saved,&last));
    std::cout << "Passed tray, single-instance and placement restart checks.\n";
}
}

int wmain(int argc, wchar_t** argv) try {
    auto temp = fs::temp_directory_path() / (L"nooklet-test-" + std::to_wstring(GetCurrentProcessId())
                 + L"-" + std::to_wstring(GetTickCount64()));
    CHECK(fs::create_directory(temp));
    CHECK(SetEnvironmentVariableW(L"NOOKLET_HOME",temp.c_str()));
    const int seconds = argc > 2 ? std::stoi(argv[2]) : 5;
    CHECK(seconds >= 1 && seconds <= 300);
    run(argc > 1 ? fs::absolute(argv[1]) : fs::absolute(argv[0]).parent_path(),seconds);
    fs::remove(temp/L"nooklet.sqlite3");
    fs::remove(temp);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
