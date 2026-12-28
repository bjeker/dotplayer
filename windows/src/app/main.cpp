// Dotplayer: window creation and messages. No browser, no server, no network.
#include <windows.h>
#include <windowsx.h>
#include <memory>
#include "app.h"

namespace {

std::unique_ptr<App> app;

float scaleOf(HWND window) {
    using GetDpi = UINT(WINAPI*)(HWND);
    const auto get = reinterpret_cast<GetDpi>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    return get ? get(window) / 96.f : 1.f;
}

LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (!app) return DefWindowProcW(window, message, wParam, lParam);
    const float scale = scaleOf(window);
    const float x = GET_X_LPARAM(lParam) / scale, y = GET_Y_LPARAM(lParam) / scale;
    switch (message) {
        case WM_PAINT: app->paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_TIMER: app->tick(); return 0;
        case WM_SIZE: InvalidateRect(window, nullptr, FALSE); return 0;
        case WM_LBUTTONDOWN: app->mouseDown(x, y); return 0;
        case WM_MOUSEMOVE: app->mouseMove(x, y); return 0;
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED: app->mouseUp(); return 0;
        case WM_MOUSEWHEEL: app->wheel(GET_WHEEL_DELTA_WPARAM(wParam) * .75f); return 0;
        case WM_KEYDOWN: app->key(wParam); return 0;
        case WM_CHAR: app->character(wchar_t(wParam)); return 0;
        case WM_HOTKEY: app->mediaKey(int(wParam)); return 0;
        case App::kLibraryReady: app->libraryReady(); return 0;
        case WM_GETMINMAXINFO: {
            auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
            limits->ptMinTrackSize = {LONG(400 * scale), LONG(640 * scale)};
            return 0;
        }
        case WM_DPICHANGED: {
            const auto* r = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(window, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
            return 0;
        }
        case WM_DESTROY:
            app.reset();
            PostQuitMessage(0);
            return 0;
        default: return DefWindowProcW(window, message, wParam, lParam);
    }
}

void enableSharpText() {
    using SetAwareness = BOOL(WINAPI*)(HANDLE);
    const auto set = reinterpret_cast<SetAwareness>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext")));
    if (set) set(reinterpret_cast<HANDLE>(-4));  // per monitor, version 2
}

void darkTitleBar(HWND window) {
    HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dwm) return;
    using SetAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    const auto set = reinterpret_cast<SetAttribute>(reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")));
    const BOOL dark = TRUE;
    if (set) set(window, 20 /* immersive dark mode */, &dark, sizeof dark);
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
    // Only load libraries from Windows itself, never from the folder the app sits in.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0);
    enableSharpText();
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return 1;

    WNDCLASSW description{};
    description.lpfnWndProc = handle;
    description.hInstance = instance;
    description.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    description.hIcon = LoadIconW(instance, L"APPICON");
    description.lpszClassName = L"Dotplayer";
    RegisterClassW(&description);

    const HDC screen = GetDC(nullptr);
    const float scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.f;
    ReleaseDC(nullptr, screen);
    HWND window = CreateWindowExW(0, L"Dotplayer", L"Dotplayer", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                  int(500 * scale), int(900 * scale), nullptr, nullptr, instance, nullptr);
    if (!window) return 1;

    const wchar_t* local = _wgetenv(L"LOCALAPPDATA");
    const std::filesystem::path settings = std::filesystem::path(local ? local : L".") / "Dotplayer" / "settings.txt";
    app = std::make_unique<App>(window, settings);
    if (!app->initialize()) {
        MessageBoxW(window, L"Windows graphics could not be started.", L"Dotplayer", MB_ICONERROR);
        return 1;
    }

    darkTitleBar(window);
    ShowWindow(window, show);
    SetTimer(window, 1, 33, nullptr);
    // Media keys work even when the window is not focused.
    const UINT keys[] = {VK_MEDIA_PLAY_PAUSE, VK_MEDIA_NEXT_TRACK, VK_MEDIA_PREV_TRACK, VK_MEDIA_STOP};
    for (int i = 0; i < 4; i++) RegisterHotKey(window, i + 1, MOD_NOREPEAT, keys[i]);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    CoUninitialize();
    return 0;
}
