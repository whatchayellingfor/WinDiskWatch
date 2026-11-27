#include "ui.h"
#include <windows.h>

namespace {

void EnableDpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using PFN_SetDpiCtx = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        auto fn = reinterpret_cast<PFN_SetDpiCtx>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
            return;
        }
    }
    SetProcessDPIAware();
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    EnableDpiAwareness();

    // Ensure minimal impact on other running applications
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);

    // Single-instance check
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, L"Local\\WinDiskWatch_SingleInstance_Mutex");
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"WinDiskWatchPopupWindowClass", nullptr);
        if (existing) {
            UINT showMsg = RegisterWindowMessageW(L"WinDiskWatch_ShowPopup_Msg");
            PostMessageW(existing, showMsg, 0, 0);
        }
        CloseHandle(hMutex);
        return 0;
    }

    int exitCode = 0;
    {
        DiskMonitorApp app(hInstance);
        if (app.Initialize()) {
            exitCode = app.RunMessageLoop();
        } else {
            exitCode = 1;
        }
    }

    if (hMutex) {
        CloseHandle(hMutex);
    }
    return exitCode;
}
