/*
 ** editor_host_win32.c - 5 functions.
 ** occ_find_editor - Find the unowned window belonging to the started editor.
 ** occ_editor_open - Launch a separate GreenC Editor process.
 ** occ_editor_tick - Attach the child after it creates a window.
 ** occ_editor_layout - Place the host and child inside the workspace.
 ** occ_editor_close - Restore a standalone Editor window on workspace exit.
 ** See also: developer_win32.h, desktop_win32.h.
 */
#include <wchar.h>
#include "developer_win32.h"

static BOOL CALLBACK occ_find_editor(HWND window, LPARAM context) {
    occ_desktop* s = (occ_desktop*)context;
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid == s->editor_pid && IsWindowVisible(window) && !GetWindow(window, GW_OWNER)) {
        s->editor_child = window;
        return FALSE;
    }

    return TRUE;
}

void occ_editor_open(occ_desktop* s) {
    if (s->editor_process || s->fixture) { return; }

    wchar_t directory[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, directory, MAX_PATH);
    wchar_t* slash = length && length < MAX_PATH ? wcsrchr(directory, L'\\') : NULL;
    if (!slash || (size_t)(slash - directory) + 8 >= MAX_PATH) { return; }
    wcscpy(slash, L"\\editor");
    wchar_t path[MAX_PATH];
    if (swprintf(path, MAX_PATH, L"%ls\\editor.exe", directory) < 0) { return; }

    union {
        FARPROC raw;
        DPI_HOSTING_BEHAVIOR (WINAPI *set)(DPI_HOSTING_BEHAVIOR);
    } host = {.raw = GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiHostingBehavior")};
    DPI_HOSTING_BEHAVIOR previous = host.set ? host.set(DPI_HOSTING_BEHAVIOR_MIXED) : DPI_HOSTING_BEHAVIOR_INVALID;
    if (previous != DPI_HOSTING_BEHAVIOR_INVALID) {
        s->editor_port = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_CLIPCHILDREN,
            0, 0, 1, 1, s->window, NULL, GetModuleHandleW(NULL), NULL);
        host.set(previous);
    }

    STARTUPINFOW startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION process = {0};
    if (!CreateProcessW(path, NULL, NULL, NULL, FALSE, 0, NULL, directory, &startup, &process)) {
        if (s->editor_port) { DestroyWindow(s->editor_port); }
        s->editor_port = NULL;
        wcscpy(s->editor_feedback, L"Install the packaged GreenC Editor to open it here.");
        InvalidateRect(s->window, NULL, FALSE);
        return;
    }

    CloseHandle(process.hThread);
    if (!s->editor_port) {
        CloseHandle(process.hProcess);
        wcscpy(s->editor_feedback, L"GreenC Editor opened in its own window.");
        InvalidateRect(s->window, NULL, FALSE);
        return;
    }

    s->editor_process = process.hProcess;
    s->editor_pid = process.dwProcessId;
    s->editor_deadline = GetTickCount64() + 12000;
    wcscpy(s->editor_feedback, L"Starting GreenC Editor…");
}

void occ_editor_tick(occ_desktop* s) {
    if (!s->editor_process) { return; }
    if (WaitForSingleObject(s->editor_process, 0) != WAIT_TIMEOUT) {
        occ_editor_close(s);
        wcscpy(s->editor_feedback, L"GreenC Editor closed.");
        InvalidateRect(s->window, NULL, FALSE);
        return;
    }

    if (s->editor_child || !s->editor_port) { return; }
    if (GetTickCount64() >= s->editor_deadline) {
        occ_editor_close(s);
        wcscpy(s->editor_feedback, L"GreenC Editor opened in its own window.");
        InvalidateRect(s->window, NULL, FALSE);
        return;
    }

    EnumWindows(occ_find_editor, (LPARAM)s);
    HWND child = s->editor_child;
    if (!child) { return; }

    s->editor_placement.length = sizeof(s->editor_placement);
    GetWindowPlacement(child, &s->editor_placement);
    LONG_PTR style = GetWindowLongPtrW(child, GWL_STYLE);
    LONG_PTR changed = (style & ~(WS_POPUP | WS_OVERLAPPEDWINDOW)) | WS_CHILD;
    if (!style) {
        s->editor_child = NULL;
        return;
    }

    SetLastError(ERROR_SUCCESS);
    if (!SetWindowLongPtrW(child, GWL_STYLE, changed) && GetLastError() != ERROR_SUCCESS) {
        s->editor_child = NULL;
        return;
    }

    SetParent(child, s->editor_port);
    if (GetParent(child) != s->editor_port) {
        SetWindowLongPtrW(child, GWL_STYLE, style);
        s->editor_child = NULL;
        return;
    }

    s->editor_style = style;
    occ_editor_layout(s);
    InvalidateRect(s->window, NULL, FALSE);
}

void occ_editor_layout(occ_desktop* s) {
    if (!s->editor_port) { return; }
    RECT available;
    if (!GetClientRect(s->window, &available)) { return; }
    i32 width = available.right > 66 ? available.right - 66 : 1;
    i32 height = available.bottom > 174 ? available.bottom - 174 : 1;
    SetWindowPos(s->editor_port, NULL, 33, 141, width, height, SWP_NOACTIVATE | SWP_NOZORDER);
    bool visible = s->view == OCC_EDITOR && s->editor_child;
    if (s->editor_child) {
        SetWindowPos(s->editor_child, NULL, 0, 0, width, height, SWP_NOACTIVATE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    ShowWindow(s->editor_port, visible ? SW_SHOWNA : SW_HIDE);
}

void occ_editor_close(occ_desktop* s) {
    HWND child = s->editor_child;
    DWORD pid = 0;
    if (child) { GetWindowThreadProcessId(child, &pid); }
    if (child && pid == s->editor_pid && GetParent(child) == s->editor_port) {
        SetParent(child, NULL);
        SetWindowLongPtrW(child, GWL_STYLE, s->editor_style);
        SetWindowPlacement(child, &s->editor_placement);
        SetWindowPos(child, NULL, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        ShowWindow(child, SW_SHOWNA);
    }

    s->editor_child = NULL;
    if (s->editor_port) { DestroyWindow(s->editor_port); }
    s->editor_port = NULL;
    if (s->editor_process) { CloseHandle(s->editor_process); }
    s->editor_process = NULL;
}
