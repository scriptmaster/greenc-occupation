/*
 ** devops_console_win32.c - 5 functions.
 ** devops_console_size - Lay out the plain-text terminal dialog.
 ** devops_console_tick - Display the current shell output and connection state.
 ** devops_console_send - Submit only explicitly entered input.
 ** devops_console_proc - Handle the modal terminal's controls and lifetime.
 ** occ_devops_console - Present the terminal without taking ownership of its shell.
 ** See also: occupation_devops.h, devops_transcript_win32.c.
 */

#include "occupation_devops.h"
#include <stdlib.h>
#include <string.h>

typedef struct devops_console {
    occupation_devops_shell* shell;
    HWND status, output, entry, send, close;
    char transcript[65537], shown[65537];
    wchar_t text[65537];
} devops_console;

static void devops_console_size(HWND window, const devops_console* panel) {
    RECT client;
    if (!GetClientRect(window, &client) || client.right < 220 || client.bottom < 126) {
        return;
    }

    int width = client.right - 24;
    int input_y = client.bottom - 38;
    MoveWindow(panel->status, 12, 10, width, 20, TRUE);
    MoveWindow(panel->output, 12, 34, width, input_y - 42, TRUE);
    MoveWindow(panel->entry, 12, input_y, width - 138, 26, TRUE);
    MoveWindow(panel->send, width - 122, input_y, 62, 26, TRUE);
    MoveWindow(panel->close, width - 56, input_y, 68, 26, TRUE);
}

static void devops_console_tick(devops_console* panel) {
    occupation_devops_state state = occ_devops_shell_status(panel->shell);
    const wchar_t* message = state == OCC_DEVOPS_CONNECTING ? L"Connecting to the approved shell…" :
        state == OCC_DEVOPS_CONNECTED ? L"Connected" : state == OCC_DEVOPS_ERROR
            ? L"The approved shell could not be connected." : L"Shell disconnected.";
    occ_devops_shell_output(panel->shell, panel->transcript, _countof(panel->transcript));
    if (strcmp(panel->transcript, panel->shown) != 0 &&
        MultiByteToWideChar(CP_UTF8, 0, panel->transcript, -1, panel->text, _countof(panel->text))) {
        strcpy(panel->shown, panel->transcript);
        SetWindowTextW(panel->output, panel->text);
        int length = GetWindowTextLengthW(panel->output);
        SendMessageW(panel->output, EM_SETSEL, (WPARAM)length, (LPARAM)length);
        SendMessageW(panel->output, EM_SCROLLCARET, 0, 0);
    }

    SetWindowTextW(panel->status, message);
    EnableWindow(panel->entry, state == OCC_DEVOPS_CONNECTED);
    EnableWindow(panel->send, state == OCC_DEVOPS_CONNECTED);
}

static void devops_console_send(devops_console* panel) {
    wchar_t wide[1000];
    char line[4096];
    if (GetWindowTextW(panel->entry, wide, _countof(wide)) > 0 &&
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, line, _countof(line), NULL, NULL) &&
        occ_devops_shell_send(panel->shell, line)) {
        SetWindowTextW(panel->entry, L"");
    }

    SecureZeroMemory(wide, sizeof(wide));
    SecureZeroMemory(line, sizeof(line));
}

static INT_PTR CALLBACK devops_console_proc(HWND window, UINT message, WPARAM action, LPARAM argument) {
    devops_console* panel = (devops_console*)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_INITDIALOG) {
        panel = (devops_console*)argument;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)panel);
        panel->status = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
            0, 0, 0, 0, window, NULL, NULL, NULL);
        panel->output = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_READONLY | ES_MULTILINE | ES_AUTOVSCROLL,
            0, 0, 0, 0, window, NULL, NULL, NULL);
        panel->entry = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            0, 0, 0, 0, window, NULL, NULL, NULL);
        panel->send = CreateWindowExW(0, L"BUTTON", L"Send", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            0, 0, 0, 0, window, (HMENU)(INT_PTR)IDOK, NULL, NULL);
        panel->close = CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            0, 0, 0, 0, window, (HMENU)(INT_PTR)IDCANCEL, NULL, NULL);
        const HWND controls[] = {panel->status, panel->output, panel->entry, panel->send, panel->close};
        for (size_t i = 0; i < _countof(controls); ++i) {
            SendMessageW(controls[i], WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
        }

        SendMessageW(panel->entry, EM_LIMITTEXT, 999, 0);
        SendMessageW(window, DM_SETDEFID, IDOK, 0);
        devops_console_size(window, panel);
        devops_console_tick(panel);
        SetTimer(window, 1, 200, NULL);

        return TRUE;
    }
    if (!panel) {
        return FALSE;
    }

    switch (message) {
        case WM_SIZE: devops_console_size(window, panel); return TRUE;
        case WM_TIMER: devops_console_tick(panel); return TRUE;
        case WM_DESTROY: KillTimer(window, 1); break;
        case WM_CLOSE: EndDialog(window, IDCANCEL); return TRUE;
        case WM_COMMAND:
            if (LOWORD(action) == IDOK) { devops_console_send(panel); return TRUE; }
            if (LOWORD(action) == IDCANCEL) { EndDialog(window, IDCANCEL); return TRUE; }
            break;
    }

    return FALSE;
}

void occ_devops_console(HWND owner, occupation_devops_shell* shell) {
    _Alignas(DWORD) struct {
        DLGTEMPLATE header;
        WORD menu, window_class;
        wchar_t title[_countof(L"Occupation terminal")];
    } layout = {{WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | DS_MODALFRAME | DS_CENTER, 0, 0, 0, 0, 429, 246},
        0, 0, L"Occupation terminal"};
    devops_console* panel;
    if (!owner || !shell) {
        return;
    }

    panel = calloc(1, sizeof(*panel));
    if (!panel) {
        return;
    }

    panel->shell = shell;
    DialogBoxIndirectParamW(GetModuleHandleW(NULL), &layout.header, owner, devops_console_proc, (LPARAM)panel);
    SecureZeroMemory(panel, sizeof(*panel));
    free(panel);
}
