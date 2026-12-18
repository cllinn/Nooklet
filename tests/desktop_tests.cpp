#include "windows/window.hpp"
#include "check.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <filesystem>
#include <iostream>
#include <vector>

using namespace nooklet;
using namespace nooklet::win;
using namespace std::chrono;
namespace fs = std::filesystem;

// Exercise the actual window procedure and child controls, without a tray icon
// or sending input to the user's desktop. Optional PNGs use the same WM_PRINT path.
namespace {
struct Driver {
    HWND hwnd;
    unsigned scale;
    bool capture;
    int p(int n) const { return px(n,scale); }
    RECT box() const { RECT b{}; GetWindowRect(hwnd,&b); return b; }
    int w() const { return dip(width(box()),scale); }
    int h() const { return dip(height(box()),scale); }
    void print(const wchar_t* filename = nullptr) {
        auto screen = GetDC(hwnd);
        auto dc = CreateCompatibleDC(screen);
        auto b = box();
        auto bmp = CreateCompatibleBitmap(screen,width(b),height(b));
        auto old = SelectObject(dc,bmp);
        SendMessageW(hwnd, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
        if (capture && filename) {
            for (auto window = GetWindow(hwnd,GW_CHILD); window; window = GetWindow(window,GW_HWNDNEXT)) {
                if (!(GetWindowLongPtrW(window,GWL_STYLE) & WS_VISIBLE)) continue;
                RECT bounds{};
                GetWindowRect(window,&bounds);
                POINT pt{bounds.left,bounds.top};
                ScreenToClient(hwnd,&pt);
                const int saved = SaveDC(dc);
                SetViewportOrgEx(dc,pt.x,pt.y,nullptr);
                SendMessageW(window,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_ERASEBKGND|PRF_NONCLIENT|PRF_CHILDREN);
                RestoreDC(dc,saved);
            }
        }
        SelectObject(dc,old);
        if (capture && filename) {
            const CLSID png = {0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
            Gdiplus::Bitmap bitmap(bmp,nullptr);
            CHECK(bitmap.Save(filename,&png) == Gdiplus::Ok);
        }
        DeleteObject(bmp);
        DeleteDC(dc);
        ReleaseDC(hwnd,screen);
    }
    void hover(int x, int y) {
        SendMessageW(hwnd,WM_MOUSEMOVE,0,MAKELPARAM(p(x),p(y)));
        print();
    }
    void click(int x,int y) {
        hover(x,y);
        auto lp = MAKELPARAM(p(x),p(y));
        SendMessageW(hwnd,WM_LBUTTONDOWN,MK_LBUTTON,lp);
        SendMessageW(hwnd,WM_LBUTTONUP,0,lp);
        print();
    }
    void move(RECT b, bool resize = false) {
        SendMessageW(hwnd,WM_ENTERSIZEMOVE,0,0);
        if (resize) SendMessageW(hwnd,WM_SIZING,WMSZ_BOTTOMRIGHT,reinterpret_cast<LPARAM>(&b));
        SetWindowPos(hwnd,nullptr,b.left,b.top,width(b),height(b),SWP_NOZORDER|SWP_NOACTIVATE);
        SendMessageW(hwnd,WM_EXITSIZEMOVE,0,0);
        print();
    }
    HWND control(Field id) const { return GetDlgItem(hwnd,static_cast<int>(id)); }
};

void testGeometry() {
    CHECK(restorePlacement("").pinned);
    CHECK(restorePlacement("100 50 370 460 96 0 0").pinned);
    CHECK(restorePlacement("100 50 370 460 96 2 0").edge == Edge::floating);
    auto preference = restorePlacement("");
    preference.pinned = false;
    CHECK(!restorePlacement(serialize(preference)).pinned);
    RECT monitor{-1920,30,0,1080};
    auto b = rect(-312,200,310,300);
    CHECK(detectEdge(b,monitor,8) == Edge::right);
    CHECK(detectEdge(rect(-1918,250,300,300),monitor,8) == Edge::left);
    CHECK(detectEdge(rect(-900,32,300,300),monitor,8) == Edge::top);
    CHECK(detectEdge(rect(-900,780,300,300),monitor,8) == Edge::floating);
    auto clamped = fit(rect(3000,-250,1600,1000),monitor,Edge::right);
    CHECK(clamped.right == 0 && clamped.top == 30);
    CHECK(handleBox(b,Edge::right,144).right == b.right);
    CHECK(width(handleBox(b,Edge::left,144)) == 15);
    CHECK(handleBox(b,Edge::top,192).top == b.top);
    CHECK(height(handleBox(b,Edge::top,192)) == 20);
    CHECK(easeSlide(-1.0) == 0 && easeSlide(2.0) == 1);
    CHECK(easeSlide(0.1) < 0.1 && easeSlide(0.9) > 0.9);
    for (unsigned dpi : {96u,120u,144u,192u}) {
        for (auto edge : {Edge::left,Edge::right,Edge::top}) {
            const auto full = fit(b,monitor,edge);
            auto prev = handleBox(full,edge,dpi);
            for (int i = 0; i <= 100; ++i) {
                const auto frame = slideBox(full,edge,dpi,easeSlide(i/100.0));
                if (i == 0) CHECK(EqualRect(&prev,&frame));
                CHECK(height(prev) <= height(frame) && width(prev) <= width(frame));
                CHECK(frame.top >= full.top && frame.bottom <= full.bottom);
                CHECK(frame.left >= full.left && frame.right <= full.right);
                if (edge == Edge::top) CHECK(frame.top == full.top);
                if (edge == Edge::right) CHECK(frame.right == full.right);
                if (edge == Edge::left) CHECK(frame.left == full.left);
                prev = frame;
            }
            CHECK(EqualRect(&prev,&full));
        }
    }
}

void exercise(const std::string& path, bool capture) {
    Store db(path);
    GraphicsSession graphics;
    Window window(path);
    auto handle = window.create(false);
    Driver ui{handle,GetDpiForWindow(handle),capture};
    const auto initial = ui.box();
    const auto area = workArea(initial);
    ui.print(L"empty.png");
    ui.click(86,ui.h()-35);
    CHECK(ui.control(Field::title));
    CHECK(ui.h() >= 507);
    SetWindowTextW(ui.control(Field::title),L"核对下周的会议安排");
    ui.click(112,314);
    ui.click(ui.w()-38,239);
    ui.click(ui.w()-72,354);
    ui.print(L"add.png");
    ui.click(ui.w()-67,ui.h()-34);
    CHECK(!ui.control(Field::title));
    auto result = db.list();
    CHECK(result.size() == 1);
    auto t = result.front();
    CHECK(t.title == "核对下周的会议安排" && t.muted && !t.due && t.owner == Owner::ai);
    CHECK(ui.h() == dip(height(initial),ui.scale));
    ui.hover(93,105);
    ui.click(ui.w()-48,117);
    CHECK(db.list().empty() && db.list(View::archive).size() == 1);
    ui.click(ui.w()-61,ui.h()-36);
    CHECK(db.list().size() == 1);
    ui.click(110,112);
    CHECK(ui.control(Field::title));
    SetWindowTextW(ui.control(Field::title),L"整理阅读清单");
    ui.click(50,314);
    ui.click(ui.w()-75,354);
    ui.click(ui.w()-65,ui.h()-34);
    CHECK(db.get(t.id).owner == Owner::user && !db.get(t.id).muted);
    ui.click(ui.w()-48,117);
    ui.click(ui.w()-61,28);
    CHECK(ui.control(Field::lead));
    CHECK(ui.control(Field::shortcut));
    ui.print(L"settings.png");
    SetWindowTextW(ui.control(Field::lead),L"25");
    SetWindowTextW(ui.control(Field::shortcut),L"shift + ctrl + 9");
    ui.click(ui.w()-38,203);
    ui.click(ui.w()-65,ui.h()-34);
    CHECK(db.reminders().leadMinutes == 25 && !db.reminders().yellow);
    CHECK(db.selectionShortcut() == "Ctrl + Shift + 9");
    db.setReminders({},db.reminders());
    SendMessageW(handle,refreshMessage,0,0);
    ui.click(ui.w()-61,28);
    SetWindowTextW(ui.control(Field::lead),L"50");
    SetWindowTextW(ui.control(Field::shortcut),L"Ctrl + Alt + 8");
    ui.click(100,325);
    ui.hover(95,112);
    ui.print(L"archive.png");
    ui.click(ui.w()-49,117);
    CHECK(db.list(View::archive).empty() && db.list().size() == 1);
    ui.click(27,28);
    wchar_t pending[8]{};
    wchar_t shortcutText[40]{};
    GetWindowTextW(ui.control(Field::lead),pending,8);
    GetWindowTextW(ui.control(Field::shortcut),shortcutText,40);
    CHECK(std::wstring(pending) == L"50");
    CHECK(std::wstring(shortcutText) == L"Ctrl + Alt + 8");
    ui.click(27,28);
    CHECK(db.reminders().leadMinutes == 30);
    CHECK(db.selectionShortcut() == "Ctrl + Shift + 9");

    const auto today = floor<days>(now());
    auto add = [&](const char* text, Owner owner, Time due, State state) {
        auto task = draft(today - days{1});
        task.title = text;
        task.owner = owner;
        task.due = due;
        task.state = state;
        return db.put(task);
    };
    add("发送本周项目简报", Owner::user, now()+minutes{15}, State::todo);
    add("整理访谈记录", Owner::ai, today+hours{23}+minutes{59}, State::doing);
    auto normal = add("和设计团队确认交付时间", Owner::user, today+days{2}+hours{15}, State::todo);
    SendMessageW(handle,refreshMessage,0,0);
    ui.hover(6,65);
    ui.print(L"tasks.png");
    ui.hover(104,175);
    ui.print(L"hover.png");
    ui.click(108,175);
    CHECK(ui.control(Field::title));
    SetWindowTextW(ui.control(Field::progress),L"已整理第一轮访谈");
    ui.print(L"editor.png");
    ui.click(27,28);
    CHECK(!ui.control(Field::title));
    normal.title = "和设计团队确认下一轮用户访谈的交付时间与材料清单";
    db.put(normal);
    SendMessageW(handle,refreshMessage,0,0);
    ui.move(rect(area.left+ui.p(30),area.top+ui.p(40),ui.p(286),ui.p(388)),true);
    CHECK(ui.w() >= 284 && ui.w() <= 288);
    ui.print(L"narrow.png");
    ui.move(rect(area.right-ui.p(287),area.top+ui.p(40),ui.p(286),ui.p(388)));
    CHECK(ui.box().right == area.right);
    auto place = restorePlacement(db.windowState());
    CHECK(place.edge == Edge::right && width(place.box) == ui.p(286));
    SendMessageW(handle,WM_APP+7,1,WM_LBUTTONUP);
    CHECK(restorePlacement(db.windowState()).edge == Edge::floating);
    SendMessageW(handle,WM_TIMER,2,0);
    CHECK(width(ui.box()) == ui.p(286));
    ui.move(rect(area.left+ui.p(80),area.top+ui.p(90),ui.p(286),ui.p(388)));
    place = restorePlacement(db.windowState());
    CHECK(place.edge == Edge::floating);
    CHECK(place.pinned);
    ui.click(ui.w()-94,28);
    CHECK(!restorePlacement(db.windowState()).pinned);
    ui.click(ui.w()-94,28);
    CHECK(restorePlacement(db.windowState()).pinned);
    auto before = GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for (int i=0;i<50;++i) ui.hover(75,100+i);
    auto after = GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    CHECK(after <= before+3);
    DestroyWindow(handle);
}
} // namespace

int main(int argc, char**) try {
    testGeometry();
    auto path = "desktop-test-" + std::to_string(steady_clock::now().time_since_epoch().count()) + ".sqlite3";
    exercise(path,argc > 1);
    fs::remove(path);
    std::cout << "Desktop interaction checks passed.\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
