#include "windows/window.hpp"
#include <algorithm>

namespace nooklet::win {
namespace {
using namespace std::chrono;
using namespace color;
constexpr int rowGap = 4;

std::wstring dateTitle(Time t) {
    auto day = floor<days>(t);
    year_month_day ymd{day};
    return std::to_wstring(unsigned(ymd.month())) + L"月" + std::to_wstring(unsigned(ymd.day())) +
        L"日  周" + std::wstring(1, L"日一二三四五六"[weekday(day).c_encoding()]);
}

std::wstring when(Time t, Time clock, bool overdue) {
    auto day = floor<days>(t), today = floor<days>(clock);
    std::wstring value = wide(formatTime(t));
    std::wstring prefix;
    if (today == day) prefix = L"今天";
    else if (day == today + days{1}) prefix = L"明天";
    else if (day == today - days{1}) prefix = L"昨天";
    else if (year_month_day(day).year() == year_month_day(today).year())
        prefix = value.substr(5,5);
    else prefix = value.substr(0,10);
    return (overdue ? L"已逾期 · " : L"") + prefix + L" " + value.substr(11);
}

std::pair<std::wstring, std::wstring> wrap(Canvas& c, const std::wstring& s, int available) {
    if (c.measure(s, 15) <= available) return {s, {}};
    size_t low = 0, high = s.size();
    while (low + 1 < high) {
        auto mid = (low + high) / 2;
        if (c.measure(std::wstring_view(s).substr(0, mid), 15) <= available) low = mid;
        else high = mid;
    }
    if (low && IS_HIGH_SURROGATE(s[low-1])) --low;
    auto space = s.rfind(L' ', low);
    if (space != std::wstring::npos && space > low * 2 / 3) low = space;
    const auto next = s.find_first_not_of(L" ", low);
    return {s.substr(0, low), next == std::wstring::npos ? L"" : s.substr(next)};
}

std::wstring metadata(const Task& task, Time clock, bool archive, bool compact) {
    std::wstring result = task.meeting ? L"日程  ·  " : L"";
    if (!task.meeting || !compact)
        result += task.owner == Owner::ai ? L"AI  ·  " : L"用户  ·  ";
    if (archive && task.completed) result += when(*task.completed, clock, false) + L" 完成";
    else {
        result += task.due ? when(*task.due, clock, !task.meeting && *task.due < clock) : L"长期";
        if (task.meeting && task.end) result += L" 至 " + when(*task.end, clock, false);
        if (task.meeting && task.due && clock >= *task.due) result += L" 已开始";
        if (task.state == State::doing && !compact) result += L"  ·  进行中";
    }
    return result;
}
} // namespace

void Window::addTarget(RECT box, Action a, Id id) { targets.push_back({box, {a,id}}); }

Target Window::hit(POINT pt) const {
    for (auto i = targets.rbegin(); i != targets.rend(); ++i)
        if (PtInRect(&i->box, pt)) return i->target;
    return {};
}

void Window::iconButton(Canvas& c, int x, int y, Action a, Icon glyph, bool active) {
    auto area = rect(x-15,y-15,30,30);
    addTarget(area, a);
    const bool over = hot.action == a;
    if (over || active) c.round(area, 9, active ? ink : hover);
    c.icon(glyph,x,y,active ? paper : over ? ink : secondary, 18, 1.6f);
}

void Window::header(Canvas& c) {
    if (page == Page::tasks) {
        c.icon(Icon::mark,28,28,ink,23,1.9f);
        c.label(L"Nooklet",rect(46,10,85,36),17,ink,true);
        iconButton(c,w-127,28,Action::calendar,Icon::calendar);
        iconButton(c,w-94,28,Action::pin,Icon::pin,place.pinned);
        iconButton(c,w-61,28,Action::settings,Icon::sliders);
    } else {
        iconButton(c,27,28,Action::back,Icon::back);
        const wchar_t* caption = page == Page::settings ? L"设置" : page == Page::archive ? L"已归档" :
                                editing.task.id ? L"编辑" : L"新建";
        c.label(caption,rect(50,10,w-104,36),17,ink,true);
        if (page == Page::edit)
            segment(c,rect((w-144)/2,10,144,36),Action::taskType,Action::meetingType,editing.task.meeting,L"任务",L"日程");
    }
    iconButton(c,w-28,28,Action::close,Icon::close);
    if (inForm()) c.line(20,55,w-20,55,line);
}

void Window::scrollHandle(Canvas& c, int from, int to) {
    if (maxOffset <= 0) return;
    const auto track = to - from;
    thumbH = std::max(22, MulDiv(track, track, maxOffset + track));
    thumbY = from + MulDiv(offset, track - thumbH, maxOffset);
    c.round(rect(w-6,thumbY,3,thumbH),2,trackingThumb || hot.action == Action::scrollbar ? dim : stroke);
    addTarget(rect(w-11, thumbY, 8, thumbH), Action::scrollbar);
}

void Window::list(Canvas& c) {
    const bool archive = page == Page::archive;
    const auto& data = archive ? archived : tasks;
    const int from = 86, to = h - (archive ? 16 : 68);
    const auto count = std::to_wstring(data.size()) + (archive ? L" 项已完成" : L" 项待办");
    c.label(archive ? L"最近完成" : dateTitle(clock),rect(21,52,w-130,26),13,secondary);
    c.label(count,rect(w-113,52,92,26),12,secondary,false,DT_RIGHT);
    viewH = to - from;
    if (data.empty()) {
        maxOffset = offset = 0;
        const auto center = (to+from) / 2;
        if (viewH > 105) {
            c.circle(w/2,center-24,22,hover,true);
            c.icon(archive ? Icon::archive : Icon::check,w/2,center-24,secondary,21,1.6f);
        }
        const int y = viewH > 105 ? center + 8 : center - 20;
        c.label(archive ? L"还没有已完成的任务" : L"暂无待办",rect(12,y,w-24,25),15,ink,true,DT_CENTER);
        if (!archive) c.label(L"从下面添加任务或日程",rect(12,y+26,w-24,22),13,secondary,false,DT_CENTER);
        return;
    }
    // Keep the row height stable when the pointer reveals the trailing button.
    const int titleX = 48, available = w - titleX - 25;
    if (layoutWidth != available || layoutDpi != place.dpi) {
        spans.clear();
        titles.clear();
        titles.reserve(data.size());
        int y = 0;
        for (const auto& task : data) {
            titles.push_back(wrap(c, wide(task.title), available));
            const auto size = titles.back().second.empty() ? 62 : 83;
            spans.emplace_back(y, size);
            y += size + rowGap;
        }
        totalY = y - rowGap;
        layoutWidth = available;
        layoutDpi = place.dpi;
    }
    maxOffset = std::max(0, totalY - viewH);
    offset = std::clamp(offset, 0, maxOffset);
    const RECT viewport = rect(0,from,w,viewH);
    int saved = c.clip(viewport);
    auto first = std::lower_bound(spans.begin(),spans.end(),offset+1,[](const auto& span,int start) {
        return span.first + span.second < start;
    });
    for (size_t i=first-spans.begin(); i < data.size(); ++i) {
        const auto& task = data[i];
        auto [rowY, rowH] = spans[i];
        rowY += from - offset;
        if (rowY >= to) break;
        const bool over = hot.id == task.id || selected == task.id;
        const auto alert = reminder(task, prefs, clock);
        const auto fill = alert == Alert::red ? blush : alert == Alert::yellow ? cream : over ? hover : paper;
        const auto detail = alert == Alert::red ? rose : alert == Alert::yellow ? brown : secondary;
        const auto indicator = alert == Alert::red ? red : alert == Alert::yellow ? yellow :
                               task.state == State::doing ? ink : RGB(176,177,180);
        auto box = rect(11, rowY, w-22, rowH);
        if (fill != paper) c.round(box,12,fill);
        RECT visible{};
        IntersectRect(&visible,&box,&viewport);
        addTarget(visible, Action::row, task.id);
        if (archive) c.icon(Icon::check,30,rowY+22,secondary,16,1.8f);
        else {
            c.circle(30,rowY+22,7,indicator);
            if (task.state == State::doing) c.circle(30,rowY+22,4,indicator,true);
        }
        int room = available - (over ? 56 : 0);
        c.label(titles[i].first,rect(titleX,rowY+9,room,24),15,ink);
        if (!titles[i].second.empty()) c.label(titles[i].second,rect(titleX,rowY+30,room,24),15,ink);
        auto meta = metadata(task,clock,archive,false);
        if (task.muted && !archive) room -= 20;
        if (c.measure(meta,12) > room) meta = metadata(task,clock,archive,true);
        const auto metaY = rowY+rowH-29;
        c.label(meta,rect(titleX,metaY,room,21),12,detail);
        if (task.muted && !archive)
            c.icon(Icon::quiet,titleX+std::min(room,c.measure(meta,12))+11,metaY+11,secondary,14,1.6f);
        if (over) {
            const auto a = archive ? Action::restore : Action::done;
            const auto pillRect = rect(w-76,rowY+(rowH-30)/2,54,30);
            c.round(pillRect,15,hot.action == a && hot.id == task.id ? RGB(65,65,65) : ink);
            c.label(archive ? L"恢复" : L"Done",pillRect,12,paper,true,DT_CENTER);
            IntersectRect(&visible, &pillRect, &viewport);
            addTarget(visible,a,task.id);
        }
    }
    c.unclip(saved);
    scrollHandle(c, from, to);
}

void Window::pill(Canvas& c, RECT area, Action a, const wchar_t* caption, bool primary) {
    addTarget(area,a);
    bool over = hot.action == a;
    c.round(area,height(area)/2,primary ? (over ? RGB(55,55,55) : ink) : (over ? hover : paper),
            primary ? CLR_INVALID : stroke);
    c.label(caption,area,14,primary ? paper : ink,true,DT_CENTER);
}

void Window::footer(Canvas& c) {
    if (inForm()) {
        c.line(20,h-69,w-20,h-69,line);
        pill(c,rect(w-196,h-54,76,38),Action::cancel,L"取消",false);
        pill(c,rect(w-110,h-54,90,38),Action::save,
             page == Page::edit && !editing.task.id ? L"添加" : L"保存",true);
    } else if (page == Page::tasks) {
        auto area = rect(16,h-56,w-32,41);
        if (recent) {
            c.round(area,14,ink);
            c.icon(Icon::check,38,h-36,paper,16);
            c.label(L"已完成", rect(54,h-55,72,39),13,paper);
            const auto undo = rect(w-90,h-55,67,39);
            addTarget(undo,Action::undo);
            c.label(L"撤销",undo,13,paper,true,DT_CENTER);
        } else {
            addTarget(area,Action::add);
            c.round(area,20,hot.action == Action::add ? RGB(237,237,237) : hover);
            c.icon(Icon::add,38,h-36,ink,18,1.8f);
            c.label(L"新建任务或日程",rect(56,h-55,w-146,39),14,ink);
            c.label(L"Ctrl + N",rect(w-108,h-55,73,39),12,secondary,false,DT_RIGHT);
        }
    }
}

COLORREF Window::handleColor() const {
    Alert level = Alert::none;
    for (const auto& task : tasks) level = std::max(level,reminder(task,prefs,clock));
    return level == Alert::red ? red : level == Alert::yellow ? yellow : secondary;
}

void Window::paint(HDC dc) {
    if (slide.active()) {
        renderSlide(dc);
        return;
    }
    if (!folded) {
        renderPanel(dc);
        return;
    }
    Canvas c(dc,fonts,place.dpi);
    c.fill(rect(0,0,w+1,h+1),paper);
    targets.clear();
    if (place.edge == Edge::top) c.round(rect(7,3,w-14,4),2,handleColor());
    else c.round(rect(3,7,4,h-14),2,handleColor());
}

void Window::renderPanel(HDC dc) {
    Canvas c(dc,fonts,place.dpi);
    c.fill(rect(0,0,w+1,h+1),paper);
    targets.clear();
    if (page == Page::calendar) {
        calendar(c);
        return;
    }
    header(c);
    if (page == Page::edit) editor(c);
    else if (page == Page::settings) settings(c);
    else list(c);
    footer(c);
}

void Window::select(int direction) {
    const auto& data = page == Page::archive ? archived : tasks;
    if (data.empty() || inForm() || spans.size() != data.size()) return;
    auto it = std::find_if(data.begin(),data.end(),[&](auto& t) { return t.id == selected; });
    int i = it == data.end() ? 0 : static_cast<int>(it-data.begin()) + direction;
    i = std::clamp(i,0,static_cast<int>(data.size())-1);
    selected = data[i].id;
    hot = {};
    auto [y, size] = spans[i];
    offset = std::clamp(offset, std::min(y,y+size-viewH),y);
    redraw();
}
} // namespace nooklet::win
