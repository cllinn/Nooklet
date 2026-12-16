#include "windows/window.hpp"
#include <exception>

using namespace nooklet::win;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) try {
    const auto path = databasePath();
    const auto name = instanceName(path);
    HANDLE lock = CreateMutexW(nullptr,FALSE,(L"Local\\" + name).c_str());
    if (!lock) throw std::runtime_error("无法启动 Nooklet");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        for (int i = 0; i < 50; ++i) {
            if (auto existing = FindWindowW(name.c_str(),nullptr)) {
                PostMessageW(existing,showMessage,0,0);
                CloseHandle(lock);
                return 0;
            }
            Sleep(50);
        }
        CloseHandle(lock);
        throw std::runtime_error("Nooklet 正在启动，请稍后重试。");
    }
    GraphicsSession graphics;
    Window window(path);
    window.create();
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0) > 0) {
        if (window.accelerators(msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CloseHandle(lock);
    return static_cast<int>(msg.wParam);
} catch (const std::exception& e) {
    MessageBoxW(nullptr,wide(e.what()).c_str(),L"Nooklet",MB_ICONERROR | MB_OK);
    return 1;
}
