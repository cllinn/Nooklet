#pragma once
#include <windows.h>
#include <filesystem>
#include <string>
#include <string_view>

namespace nooklet::win {
std::wstring wide(std::string_view str);
std::string utf8(std::wstring_view str);
std::string databasePath();
std::wstring instanceName(std::string_view path);
std::filesystem::path programDirectory();
std::filesystem::path scriptPath(const wchar_t* name);
void notifyDesktop(std::string_view path);
bool startupEnabled();
void setStartupEnabled(bool enabled);
constexpr UINT refreshMessage = WM_APP + 11;
constexpr UINT showMessage = WM_APP + 12;
} // namespace nooklet::win
