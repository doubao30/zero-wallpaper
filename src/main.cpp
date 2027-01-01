#include "app.h"
#include "app_messages.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wtypes.h>
#include <gdiplus.h>
#include <cwchar>

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int) {
    SetProcessDPIAware();

    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\zero-wallpaper-single-instance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = nullptr;
        for (int i = 0; i < 30 && !existing; ++i) {
            existing = FindWindowW(L"ZeroWallpaperMainWindow", nullptr);
            if (!existing) Sleep(50);
        }
        if (existing) PostMessageW(existing, ZW_WM_SHOW, 0, 0);
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    Gdiplus::GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiToken, &gdiInput, nullptr) != Gdiplus::Ok) {
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    bool startHidden = lpCmdLine && wcsstr(lpCmdLine, L"--autostart") != nullptr;
    int rc = zw::runApplication(hInstance, startHidden);

    Gdiplus::GdiplusShutdown(gdiToken);
    if (mutex) CloseHandle(mutex);
    return rc;
}
