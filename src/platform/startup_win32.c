/*
 ** startup_win32.c - 5 functions.
 ** occ_workspace_paths - Resolve local data and the browser profile.
 ** occ_fixture_scene - Initialize one synthetic screenshot state.
 ** occ_preferences - Read or save native display preferences.
 ** occ_message_loop - Show and run a borderless Windows workspace.
 ** occ_workspace_run - Parse arguments and own process resources.
 ** See also: workspace_win32.c, desktop_win32.h.
 */
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdlib.h>
#include <wchar.h>
#include "desktop_win32.h"

LRESULT CALLBACK occ_workspace_proc(HWND window, UINT message, WPARAM key, LPARAM arg);

static bool occ_workspace_paths(occ_desktop* s) {
    wchar_t folder[MAX_PATH];
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, MAX_PATH);
    if (!length || length >= MAX_PATH) { return false; }
    if (swprintf(s->path, MAX_PATH, L"%ls\\GreenC\\OccupationNative", folder) < 0 ||
        swprintf(s->profile, MAX_PATH, L"%ls\\Browser", s->path) < 0) { return false; }
    if (s->fixture) { return true; }

    i32 result = SHCreateDirectoryExW(NULL, s->path, NULL);
    return result == ERROR_SUCCESS || result == ERROR_ALREADY_EXISTS || result == ERROR_FILE_EXISTS;
}

static bool occ_fixture_scene(occ_desktop* s, const wchar_t* name) {
    s->fixture = true;
    s->view = OCC_TASKS;
    if (!wcscmp(name, L"sprint-board")) { return true; }
    if (!wcscmp(name, L"sprint-backlog")) { s->task_view = 1; return true; }
    if (!wcscmp(name, L"sprint-reports")) { s->task_view = 2; return true; }
    if (!wcscmp(name, L"engage-reminders")) { s->view = OCC_ENGAGE; s->engage = 4; return true; }
    if (!wcscmp(name, L"engage-email")) { s->view = OCC_ENGAGE; s->engage = 0; return true; }
    if (!wcscmp(name, L"journal")) { s->view = OCC_DOCS; return true; }
    if (!wcscmp(name, L"timesheet")) { s->view = OCC_DOCS; s->timesheet_fixture = true; return true; }
    if (!wcscmp(name, L"settings")) { s->view = OCC_SETTINGS; return true; }
    if (!wcscmp(name, L"calls-page")) { s->view = OCC_CALLS; return true; }
    if (!wcscmp(name, L"browser-light")) { s->view = OCC_BROWSER; return true; }
    if (!wcscmp(name, L"browser-dark")) { s->view = OCC_BROWSER; s->dark = true; return true; }
    return false;
}

static void occ_preferences(occ_desktop* s, bool save) {
    if (s->fixture) { return; }
    wchar_t path[MAX_PATH];
    if (swprintf(path, MAX_PATH, L"%ls\\workspace.ini", s->path) < 0) { return; }
    if (!save) {
        UINT control = GetPrivateProfileIntW(L"Display", L"Control", 1, path);
        UINT font = GetPrivateProfileIntW(L"Display", L"Font", 1, path);
        s->control = control < 3 ? control : 1;
        s->font = font < 3 ? font : 1;
        s->dark = GetPrivateProfileIntW(L"Display", L"Dark", 0, path) != 0;
        return;
    }

    const wchar_t* options[] = {L"0", L"1", L"2"};
    WritePrivateProfileStringW(L"Display", L"Control", options[s->control], path);
    WritePrivateProfileStringW(L"Display", L"Font", options[s->font], path);
    WritePrivateProfileStringW(L"Display", L"Dark", s->dark ? L"1" : L"0", path);
}

static int occ_message_loop(occ_desktop* s, HWND window) {
    if (s->smoke) {
        ShowWindow(window, SW_SHOWNOACTIVATE);
        if (!SetTimer(window, 2, 250, NULL)) { DestroyWindow(window); return 1; }
    } else {
        ShowWindow(window, SW_SHOW);
#ifdef OCC_WITH_DATA
        s->snapshot = occupation_data_create();
#endif
        occ_sync(s, NULL, NULL);
        SetTimer(window, 1, 12000, NULL);
        SetTimer(window, 3, 5000, NULL);
        SetTimer(window, 4, 250, NULL);
        SetTimer(window, 5, 1000, NULL);
    }

    UpdateWindow(window);
    MSG message = {0};
    BOOL ready;
    while ((ready = GetMessageW(&message, NULL, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    return ready < 0 || s->capture_failed ? 1 : (int)message.wParam;
}

int occ_workspace_run(int argc, char** argv) {
    (void)argc;
    (void)argv;
    int count = 0;
    wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!args) { return 1; }

    occ_desktop state = {.control = 1, .font = 1, .drop_lane = SIZE_MAX};
    bool screenshot = count == 4 && !wcscmp(args[1], L"--capture");
    if (screenshot && !occ_fixture_scene(&state, args[2])) {
        LocalFree(args);
        return 2;
    }
    if (count == 3 && !wcscmp(args[1], L"--smoke") && wcslen(args[2]) < MAX_PATH) {
        state.smoke = true;
        state.fixture = true;
        wcscpy(state.smoke_path, args[2]);
    }
    if (!screenshot && !state.smoke && count != 1) {
        LocalFree(args);
        return 2;
    }

    if (!occ_workspace_paths(&state)) { LocalFree(args); return 1; }
    occ_preferences(&state, false);
    SetProcessDPIAware();
    HRESULT apartment = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_DATE_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    InitializeCriticalSection(&state.gate);
    WNDCLASSW klass = {0};
    klass.lpfnWndProc = occ_workspace_proc;
    klass.hInstance = GetModuleHandleW(NULL);
    klass.hCursor = LoadCursorW(NULL, IDC_ARROW);
    klass.lpszClassName = L"GreenC.Occupation.Native";
    BOOL registered = RegisterClassW(&klass) != 0;

    MONITORINFO monitor = {.cbSize = sizeof(monitor)};
    POINT zero = {0};
    GetMonitorInfoW(MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY), &monitor);
    RECT bounds = screenshot ? (RECT){0, 0, 1920, 1080} : monitor.rcMonitor;
    HWND window = registered ? CreateWindowExW(state.smoke ? WS_EX_NOACTIVATE : 0, klass.lpszClassName,
        L"Occupation", WS_POPUP | WS_CLIPCHILDREN, bounds.left, bounds.top,
        bounds.right - bounds.left, bounds.bottom - bounds.top, NULL, NULL, klass.hInstance, &state) : NULL;
    int result = 1;
    if (window) {
        if (screenshot) {
            result = occ_capture_bmp(&state, args[3], 1920, 1080) ? 0 : 1;
            DestroyWindow(window);
        } else {
            result = occ_message_loop(&state, window);
            if (IsWindow(window)) { DestroyWindow(window); }
        }
    }

    occ_sync_shutdown(&state);
    occ_preferences(&state, true);
    DeleteCriticalSection(&state.gate);
    if (SUCCEEDED(apartment)) { CoUninitialize(); }
    LocalFree(args);
    return result;
}
