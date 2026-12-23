#include "windows/window.hpp"
#include <algorithm>

namespace nooklet::win {
namespace {
using namespace std::chrono;
using namespace color;

constexpr COLORREF blue = RGB(47,87,167), sky = RGB(232,240,255);
constexpr COLORREF teal = RGB(10,112,94), mint = RGB(221,246,238);
constexpr COLORREF faint = RGB(248,249,251);
constexpr auto firstDay = local_days{year{1601}/1/1};
constexpr auto lastDay = local_days{year{9999}/12/31};
constexpr const wchar_t* week[] = {L"周一",L"周二",L"周三",L"周四",L"周五",L"周六",L"周日"};

std::wstring clockText(const Task& task) {
    return wide(formatTime(*task.due).substr(11));
}
} // namespace

void Window::openCalendar() {
    const auto work = workArea(place.box);
    const int cx = std::min(width(work),unit(1120)), cy = std::min(height(work),unit(760));
    auto box = rect(work.left+(width(work)-cx)/2,work.top+(height(work)-cy)/2,cx,cy);
    preview = CalendarView{floor<days>(now()),{box,place.dpi,Edge::floating,place.pinned}};
    choosePage(Page::calendar);
}

void Window::selectDay(local_days day) {
    preview->day = std::clamp(day,firstDay,lastDay);
    offset = wheelRemainder = 0;
    hot = {};
    redraw();
}

void Window::changeMonth(int delta) {
    const year_month_day day{preview->day};
    const auto month = day.year()/day.month() + months{delta};
    const auto lastDate = (month/last).day();
    selectDay(local_days{month/std::min(day.day(),lastDate)});
}

void Window::calendar(Canvas& c) {
    const auto chosen = preview->day;
    const auto today = floor<days>(clock);
    const year_month_day date{chosen};
    const auto month = date.year()/date.month();
    const local_days begin{month/1}, end{(month+months{1})/1};
    const auto start = begin - days{weekday(begin).iso_encoding()-1};
    const int rows = std::max(5,static_cast<int>(((end-start).count()+6)/7));
    const int split = w - std::clamp(w/4,228,320);
    const int left = 20, right = split-20, top = 144, bottom = h-20;

    // Active rows already sort by deadline/start time, with undated tasks at the end.
    auto from = [&](local_days day) {
        return std::lower_bound(tasks.begin(),tasks.end(),day,[](const Task& t, local_days d) {
            return t.due && *t.due < d;
        });
    };
    const auto monthCount = from(end)-from(begin);
    iconButton(c,27,28,Action::back,Icon::back);
    c.label(L"日历预览",rect(50,10,130,36),17,ink,true);
    c.circle(w-251,28,5,blue,true);
    c.label(L"任务截止",rect(w-239,10,72,36),13,secondary);
    c.circle(w-155,28,5,teal,true);
    c.label(L"日程时间",rect(w-143,10,72,36),13,secondary);
    iconButton(c,w-28,28,Action::close,Icon::close);
    c.line(0,55,w,55,line);

    const auto monthText = std::to_wstring(int(date.year())) + L" 年 " +
                           std::to_wstring(unsigned(date.month())) + L" 月";
    c.label(monthText,rect(left,65,168,40),23,ink,true);
    c.label(std::to_wstring(monthCount)+L" 项安排",rect(left+170,69,110,36),13,secondary);
    pill(c,rect(right-142,69,64,32),Action::today,L"今天",false);
    iconButton(c,right-53,85,Action::prevMonth,Icon::previous);
    iconButton(c,right-15,85,Action::nextMonth,Icon::forward);

    auto x = [&](int column) { return left+(right-left)*column/7; };
    auto y = [&](int row) { return top+(bottom-top)*row/rows; };
    for (int col=0; col<7; ++col)
        c.label(week[col],{x(col),top-34,x(col+1),top-2},13,col>=5 ? dim : secondary,false,DT_CENTER);

    auto first = from(start);
    for (int i=0; i<rows*7; ++i) {
        const auto day = start+days{i};
        const auto next = from(day+days{1});
        const int row = i/7, col = i%7;
        RECT cell{x(col),y(row),x(col+1),y(row+1)};
        const Target target{Action::pickDay,day.time_since_epoch().count()};
        const bool current = day >= begin && day < end;
        const bool active = day == chosen;
        if (day >= firstDay && day <= lastDay) addTarget(cell,target.action,target.id);
        if (!current || col>=5 || hot == target || active)
            c.fill(cell,active ? RGB(244,247,255) : hot == target ? hover : faint);
        const int cx = cell.left+18, cy = cell.top+16;
        if (day == today) c.circle(cx,cy,12,ink,true);
        c.label(std::to_wstring(unsigned(year_month_day{day}.day())),rect(cx-14,cy-12,28,24),13,
                day == today ? paper : !current ? dim : active ? blue : ink,active || day == today,DT_CENTER);

        const int slots = std::max(0,(height(cell)-32)/22);
        const int shown = std::min(slots,static_cast<int>(next-first));
        if (next-first > shown)
            c.label(L"+"+std::to_wstring(next-first-shown),rect(cell.left+33,cy-11,width(cell)-40,22),
                    12,secondary,true,DT_RIGHT);
        for (int j=0; j<shown; ++j) {
            const auto& task = first[j];
            auto chip = rect(cell.left+4,cell.top+30+j*22,width(cell)-8,20);
            c.round(chip,5,task.meeting ? mint : sky);
            chip.left += 5;
            chip.right -= 3;
            auto chipTime = clockText(task);
            if (task.meeting && task.end) chipTime += L"–" + wide(formatTime(*task.end).substr(11));
            c.label(chipTime+L"  "+wide(task.title),chip,12,task.meeting ? teal : blue);
        }
        first = next;
    }
    for (int col=0; col<=7; ++col) c.line(x(col),top,x(col),bottom,line);
    for (int row=0; row<=rows; ++row) c.line(left,y(row),right+1,y(row),line);
    const int index = static_cast<int>((chosen-start).count());
    const int col = index%7, row = index/7;
    c.round({x(col)+1,y(row)+1,x(col+1),y(row+1)},6,CLR_INVALID,blue);

    // Day agenda keeps every entry accessible even when only one chip fits in the grid.
    c.line(split,56,split,h,line);
    const auto a = from(chosen), b = from(chosen+days{1});
    const auto dayText = std::to_wstring(unsigned(date.month())) + L" 月 " +
                         std::to_wstring(unsigned(date.day())) + L" 日";
    c.label(dayText,rect(split+20,65,146,40),20,ink,true);
    c.label(week[col],rect(w-80,65,58,40),14,secondary,false,DT_RIGHT);
    c.label((chosen == today ? L"今天 · " : L"") + std::to_wstring(b-a)+L" 项安排",
            rect(split+20,105,w-split-40,24),13,secondary);
    constexpr int itemHeight = 108;
    viewH = bottom-top;
    maxOffset = std::max(0,static_cast<int>(b-a)*itemHeight-viewH);
    offset = std::clamp(offset,0,maxOffset);
    const RECT viewport{split+1,top,w,bottom};
    const auto saved = c.clip(viewport);
    if (a == b) {
        c.icon(Icon::calendar,(split+w)/2,top+70,dim,30);
        c.label(L"当天没有安排",rect(split,top+96,w-split,26),14,secondary,false,DT_CENTER);
    }
    for (int i=offset/itemHeight; i<b-a; ++i) {
        const int yy = top+i*itemHeight-offset;
        if (yy >= bottom) break;
        const auto& task = a[i];
        const int tx = split+24, room = w-tx-20;
        auto area = rect(split+10,yy,w-split-20,itemHeight-4);
        RECT visible{};
        IntersectRect(&visible,&area,&viewport);
        addTarget(visible,Action::row,task.id);
        if (hot == Target{Action::row,task.id}) c.round(area,10,hover);
        const auto accent = task.meeting ? teal : blue;
        c.circle(tx+4,yy+18,4,accent,true);
        auto agendaTime = clockText(task);
        if (task.meeting && task.end) agendaTime += L"–" + wide(formatTime(*task.end).substr(11));
        c.label(agendaTime+(task.meeting ? L"   日程" : L"   任务截止"),
                rect(tx+16,yy+6,room-36,24),13,accent,true);
        if (task.muted) c.icon(Icon::quiet,w-30,yy+18,secondary,15);
        auto text = wide(task.title);
        c.paragraph(text,rect(tx,yy+32,room,43),15);
        std::wstring detail = task.owner == Owner::ai ? L"AI" : L"用户";
        detail += task.state == State::doing ? L"  ·  进行中" : L"  ·  待办";
        const bool overdue = !task.meeting && *task.due < clock;
        if (overdue) detail += L"  ·  已逾期";
        if (task.meeting && *task.due <= clock) detail += L"  ·  已开始";
        c.label(detail,rect(tx,yy+(c.measure(text,15)>room ? 76 : 58),room,22),12,overdue ? rose : secondary);
        c.line(split+20,yy+itemHeight-2,w-20,yy+itemHeight-2,line);
    }
    c.unclip(saved);
    scrollHandle(c,top,bottom);
}
} // namespace nooklet::win
