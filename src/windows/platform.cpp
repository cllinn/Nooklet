#include "windows/platform.hpp"
#include <shlobj.h>
#include <filesystem>
#include <stdexcept>

namespace nooklet::win {
std::wstring wide(std::string_view s) {
    if (s.empty()) return {};
    const int length = static_cast<int>(s.size());
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), length, nullptr, 0);
    if (!size) throw std::runtime_error("无效的 UTF-8 文本");
    std::wstring result(size, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), length, result.data(), size);
    return result;
}

std::string utf8(std::wstring_view s) {
    if (s.empty()) return {};
    const int length = static_cast<int>(s.size());
    const auto size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), length, nullptr, 0, nullptr, nullptr);
    if (!size) throw std::runtime_error("无效的 Unicode 文本");
    std::string result(size, 0);
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), length, result.data(), size, nullptr, nullptr);
    return result;
}

std::string databasePath() {
    namespace fs = std::filesystem;
    fs::path folder;
    const auto size = GetEnvironmentVariableW(L"NOOKLET_HOME", nullptr, 0);
    if (size) {
        std::wstring value(size, 0);
        const auto n = GetEnvironmentVariableW(L"NOOKLET_HOME", value.data(), size);
        if (!n || n >= size) throw std::runtime_error("无法读取 NOOKLET_HOME");
        value.resize(n);
        folder = value;
        if (!folder.is_absolute()) throw std::runtime_error("NOOKLET_HOME 需要绝对路径");
    } else {
        PWSTR local = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)))
            throw std::runtime_error("无法定位本地应用数据目录");
        folder = fs::path(local) / L"Nooklet";
        CoTaskMemFree(local);
    }
    std::error_code error;
    fs::create_directories(folder, error);
    if (error) throw std::runtime_error("无法创建数据目录 " + utf8(folder.native()));
    return utf8((folder / L"nooklet.sqlite3").lexically_normal().native());
}

std::wstring instanceName(std::string_view path) {
    auto key = wide(path);
    CharLowerBuffW(key.data(), static_cast<DWORD>(key.size()));
    // A stable per-database window class, independent of the executable location.
    unsigned long long hash = 14695981039346656037ULL;
    for (auto c : key) hash = (hash ^ c) * 1099511628211ULL;
    return L"Nooklet.Desktop." + std::to_wstring(hash);
}

std::filesystem::path programDirectory() {
    std::wstring module(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr,module.data(),static_cast<DWORD>(module.size()));
    if (!length || length >= module.size()) throw std::runtime_error("无法定位 Nooklet 程序目录");
    module.resize(length);
    return std::filesystem::path(module).parent_path();
}

std::filesystem::path scriptPath(const wchar_t* name) {
    namespace fs = std::filesystem;
    const auto folder = programDirectory();
    auto script = folder / L"scripts" / name;
    if (!fs::is_regular_file(script)) script = folder.parent_path() / L"scripts" / name;
    return script;
}

void notifyDesktop(std::string_view path) {
    if (auto hwnd = FindWindowW(instanceName(path).c_str(), nullptr))
        PostMessageW(hwnd, refreshMessage, 0, 0);
}
} // namespace nooklet::win
