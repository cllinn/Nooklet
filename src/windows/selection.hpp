#pragma once
#include "core/task.hpp"
#include <windows.h>
#include <future>

namespace nooklet::win {
struct Shortcut {
    UINT modifiers = MOD_CONTROL | MOD_ALT | MOD_SHIFT;
    UINT key = 'T';
    bool operator==(const Shortcut&) const = default;
};
Shortcut parseShortcut(std::wstring_view text);
std::wstring formatShortcut(Shortcut shortcut);
std::future<Task> selectionTask(HWND foreground, std::time_t capturedAt);
} // namespace nooklet::win
