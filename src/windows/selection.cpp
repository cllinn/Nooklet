#include "windows/selection.hpp"
#include "windows/platform.hpp"
#include <ole2.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cwchar>
#include <cwctype>
#include <memory>
#include <sstream>
#include <thread>
#include <vector>

namespace nooklet::win {
namespace {
using Microsoft::WRL::ComPtr;
constexpr int maxTextLength = 2400;

struct Close {
    void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, Close>;

struct Apartment {
    HRESULT result = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
};

std::optional<std::wstring> automationSelection() {
    Apartment apartment;
    ComPtr<IUIAutomation2> automation;
    if (FAILED(apartment.result) || FAILED(CoCreateInstance(__uuidof(CUIAutomation8),nullptr,
            CLSCTX_INPROC_SERVER,IID_PPV_ARGS(automation.GetAddressOf())))) return std::nullopt;
    automation->put_ConnectionTimeout(350);
    automation->put_TransactionTimeout(350);

    ComPtr<IUIAutomationElement> element;
    ComPtr<IUIAutomationTreeWalker> walker;
    if (FAILED(automation->GetFocusedElement(&element)) || FAILED(automation->get_RawViewWalker(&walker)))
        return std::nullopt;
    for (int depth = 0; element && depth < 8; ++depth) {
        BOOL password = FALSE;
        if (SUCCEEDED(element->get_CurrentIsPassword(&password)) && password)
            throw Invalid("无法从密码输入框提取待办。");

        ComPtr<IUIAutomationTextPattern> pattern;
        SupportedTextSelection support = SupportedTextSelection_None;
        if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TextPatternId,IID_PPV_ARGS(pattern.GetAddressOf()))) &&
            pattern && SUCCEEDED(pattern->get_SupportedTextSelection(&support)) && support != SupportedTextSelection_None) {
            ComPtr<IUIAutomationTextRangeArray> ranges;
            int count = 0;
            if (FAILED(pattern->GetSelection(&ranges)) || !ranges || FAILED(ranges->get_Length(&count)))
                return std::nullopt;
            std::wstring text;
            for (int i = 0; i < count; ++i) {
                ComPtr<IUIAutomationTextRange> range;
                BSTR value = nullptr;
                if (FAILED(ranges->GetElement(i,&range)) || !range ||
                    FAILED(range->GetText(maxTextLength + 1,&value))) return std::nullopt;
                const std::unique_ptr<wchar_t, decltype(&SysFreeString)> selected(value,SysFreeString);
                if (const auto length = SysStringLen(value)) {
                    if (!text.empty()) text += L'\n';
                    text.append(value,length);
                    if (text.size() > maxTextLength) return text;
                }
            }
            return text;
        }
        ComPtr<IUIAutomationElement> parent;
        if (FAILED(walker->GetParentElement(element.Get(),&parent))) break;
        element = std::move(parent);
    }
    return std::nullopt;
}

bool sameFocus(HWND foreground, HWND focus) {
    if (!foreground || GetForegroundWindow() != foreground) return false;
    GUITHREADINFO info{sizeof(info)};
    return GetGUIThreadInfo(GetWindowThreadProcessId(foreground,nullptr),&info) && info.hwndFocus == focus;
}

std::wstring copySelection(HWND foreground, HWND focus) {
    // Let the user release the shortcut before sending Ctrl+C to the same control.
    for (int i = 0; i < 100; ++i) {
        if (!sameFocus(foreground,focus)) return {};
        if (GetAsyncKeyState(VK_CONTROL) >= 0 && GetAsyncKeyState(VK_MENU) >= 0 && GetAsyncKeyState(VK_SHIFT) >= 0)
            break;
        if (i == 99) return {};
        Sleep(15);
    }
    DWORD source = 0;
    GetWindowThreadProcessId(foreground,&source);
    const DWORD before = GetClipboardSequenceNumber();
    std::array<INPUT,4> keys{};
    for (auto& key : keys) key.type = INPUT_KEYBOARD;
    keys[0].ki.wVk = keys[3].ki.wVk = VK_CONTROL;
    keys[1].ki.wVk = keys[2].ki.wVk = 'C';
    keys[2].ki.dwFlags = keys[3].ki.dwFlags = KEYEVENTF_KEYUP;
    if (!sameFocus(foreground,focus) || SendInput(static_cast<UINT>(keys.size()),keys.data(),sizeof(INPUT)) != keys.size())
        return {};

    // Never import a stale clipboard entry or a copy from another application.
    for (int i = 0; i < 60 && sameFocus(foreground,focus); ++i) {
        if (GetClipboardSequenceNumber() != before && OpenClipboard(nullptr)) {
            DWORD owner = 0;
            if (auto window = GetClipboardOwner()) GetWindowThreadProcessId(window,&owner);
            std::array<wchar_t,maxTextLength + 1> text{};
            size_t length = 0;
            if (owner && owner == source && GetClipboardSequenceNumber() != before) {
                if (auto data = GetClipboardData(CF_UNICODETEXT)) {
                    if (auto value = static_cast<const wchar_t*>(GlobalLock(data))) {
                        const auto limit = std::min(GlobalSize(data) / sizeof(wchar_t),text.size());
                        const auto end = std::wmemchr(value,L'\0',limit);
                        length = end ? static_cast<size_t>(end - value) : limit;
                        std::copy_n(value,length,text.data());
                        GlobalUnlock(data);
                    }
                }
            }
            CloseClipboard();
            if (owner == source) return std::wstring(text.data(),length);
        }
        Sleep(15);
    }
    return {};
}

std::wstring readSelection(HWND foreground, HWND focus) {
    if (!sameFocus(foreground,focus)) return {};
    const auto text = automationSelection();
    if (!sameFocus(foreground,focus)) return {};
    return text && !text->empty() ? *text : copySelection(foreground,focus);
}

struct Pipe {
    Handle read, write;
};

Pipe pipe(bool childReads) {
    SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read,&write,&security,16384)) throw std::runtime_error("无法打开本地推理管道");
    Pipe result{Handle(read),Handle(write)};
    if (!SetHandleInformation(childReads ? write : read,HANDLE_FLAG_INHERIT,0))
        throw std::runtime_error("无法配置本地推理管道");
    return result;
}

struct ProcessAttributes {
    LPPROC_THREAD_ATTRIBUTE_LIST list = nullptr;
    ~ProcessAttributes() { if (list) DeleteProcThreadAttributeList(list); }
};

std::string analyze(std::wstring_view text, std::time_t capturedAt) {
    const auto script = scriptPath(L"selection_task.py");
    if (!std::filesystem::is_regular_file(script)) throw Invalid("没有找到划词提取脚本，请检查 Nooklet 文件是否完整。");
    std::wstring python(32768,L'\0');
    const DWORD found = SearchPathW(nullptr,L"python.exe",nullptr,static_cast<DWORD>(python.size()),python.data(),nullptr);
    if (!found || found >= python.size())
        throw Invalid("划词提取需要 Python 3.11 或更新版本，请安装并加入 PATH。");
    python.resize(found);
    auto command = L"\"" + python + L"\" -E -s \"" + script.native() + L"\" " + std::to_wstring(capturedAt);

    auto input = pipe(true), output = pipe(false);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = input.read.get();
    startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = output.write.get();
    HANDLE inherited[]{input.read.get(),output.write.get()};
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    std::vector<unsigned char> storage(bytes);
    ProcessAttributes attributes;
    auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(list,1,0,&bytes)) throw std::runtime_error("无法准备本地推理进程");
    attributes.list = list;
    startup.lpAttributeList = list;
    if (!UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherited,sizeof(inherited),nullptr,nullptr))
        throw std::runtime_error("无法配置本地推理进程");

    Handle job(CreateJobObjectW(nullptr,nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job.get(),JobObjectExtendedLimitInformation,&limits,sizeof(limits)))
        throw std::runtime_error("无法管理本地推理进程");
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(python.c_str(),command.data(),nullptr,nullptr,TRUE,
            CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
            nullptr,programDirectory().c_str(),&startup.StartupInfo,&info))
        throw std::runtime_error("无法启动本地推理，请检查 Python 安装。");
    Handle process(info.hProcess), thread(info.hThread);
    if (!AssignProcessToJobObject(job.get(),process.get())) {
        TerminateProcess(process.get(),1);
        throw std::runtime_error("无法管理本地推理进程");
    }
    if (ResumeThread(thread.get()) == static_cast<DWORD>(-1)) throw std::runtime_error("无法启动本地推理进程");
    input.read.reset();
    output.write.reset();
    const auto request = utf8(text);
    DWORD written = 0;
    if (!WriteFile(input.write.get(),request.data(),static_cast<DWORD>(request.size()),&written,nullptr) || written != request.size())
        throw std::runtime_error("无法发送选中的文字给本地模型");
    input.write.reset();

    if (WaitForSingleObject(process.get(),240000) != WAIT_OBJECT_0)
        throw std::runtime_error("本地模型未及时返回，请重试。");
    DWORD exitCode = 0, available = 0, count = 0;
    std::array<char,4096> buffer{};
    if (!GetExitCodeProcess(process.get(),&exitCode) || exitCode != 0 ||
        !PeekNamedPipe(output.read.get(),nullptr,0,nullptr,&available,nullptr) || !available ||
        available > buffer.size() || !ReadFile(output.read.get(),buffer.data(),available,&count,nullptr))
        throw std::runtime_error("本地提取进程失败，请检查 Python 和推理组件安装。");
    return std::string(buffer.data(),count);
}

Task extract(HWND foreground, HWND focus, std::time_t capturedAt) {
    const auto text = readSelection(foreground,focus);
    if (std::all_of(text.begin(),text.end(),[](wchar_t c) { return iswspace(c) || c == 0; }))
        throw Invalid("没有读到选中文字。请在能复制文字的应用中选择一段文字后重试。");
    if (text.size() > maxTextLength) throw Invalid("选中的文字太长，请只选择与待办相关的段落。");
    auto response = analyze(text,capturedAt);
    if (!response.empty() && response.back() == '\n') response.pop_back();
    if (response == "NO_SELECTION") throw Invalid("选中的文字为空。");
    if (response == "NO_TASK") throw Invalid("选中的文字里未识别到待办。");
    if (response.starts_with("ERROR\n")) throw Invalid(response.substr(6));
    const auto separator = response.find('\n',5);
    if (!response.starts_with("TASK\n") || separator == std::string::npos)
        throw Invalid("本地模型返回了无效的任务结果。");
    auto task = draft(localTime(capturedAt));
    const auto due = response.substr(5,separator - 5);
    if (!due.empty()) task.due = parseTime(due);
    task.title = response.substr(separator + 1);
    return task;
}
} // namespace

Shortcut parseShortcut(std::wstring_view text) {
    std::wistringstream input{std::wstring(text)};
    std::wstring part;
    Shortcut shortcut{0,0};
    const auto invalid = [] {
        return Invalid("请输入至少两个修饰键与一个字母或数字，例如 Ctrl + Alt + Shift + T。");
    };
    while (std::getline(input,part,L'+')) {
        const auto first = part.find_first_not_of(L" \t");
        if (first == std::wstring::npos || shortcut.key) throw invalid();
        auto token = part.substr(first,part.find_last_not_of(L" \t") - first + 1);
        for (auto& letter : token) letter = static_cast<wchar_t>(towupper(letter));
        UINT flag = 0;
        if (token == L"CTRL") flag = MOD_CONTROL;
        else if (token == L"ALT") flag = MOD_ALT;
        else if (token == L"SHIFT") flag = MOD_SHIFT;
        else if (token.size() == 1 && ((token[0] >= L'A' && token[0] <= L'Z') || (token[0] >= L'0' && token[0] <= L'9')))
            shortcut.key = token[0];
        else throw invalid();
        if (shortcut.modifiers & flag) throw invalid();
        shortcut.modifiers |= flag;
    }
    if (!shortcut.key || text.ends_with(L'+') || std::popcount(shortcut.modifiers) < 2) throw invalid();
    return shortcut;
}

std::wstring formatShortcut(Shortcut shortcut) {
    std::wstring result;
    if (shortcut.modifiers & MOD_CONTROL) result += L"Ctrl + ";
    if (shortcut.modifiers & MOD_ALT) result += L"Alt + ";
    if (shortcut.modifiers & MOD_SHIFT) result += L"Shift + ";
    return result + static_cast<wchar_t>(shortcut.key);
}

std::future<Task> selectionTask(HWND foreground, std::time_t capturedAt) {
    GUITHREADINFO info{sizeof(info)};
    if (foreground) GetGUIThreadInfo(GetWindowThreadProcessId(foreground,nullptr),&info);
    std::packaged_task<Task()> work([foreground, focus = info.hwndFocus, capturedAt] {
        return extract(foreground,focus,capturedAt);
    });
    auto result = work.get_future();
    std::thread(std::move(work)).detach();
    return result;
}
} // namespace nooklet::win
