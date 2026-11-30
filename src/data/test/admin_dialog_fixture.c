/*
 ** admin_dialog_fixture.c - 3 functions.
 ** fixture_dialog_find - Find the dialog owned by the fixture's UI thread.
 ** fixture_verify_controls - Verify the loaded role and assignment control states.
 ** main - Run the native administration dialog against a test workspace.
 ** See also: workspace_fixture.py, ../../src/platform/admin_dialog_win32.c.
 */
#include "../../src/platform/admin_dialog_win32.h"

#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

typedef struct {
    DWORD thread;
    HWND dialog;
    bool verified;
} fixture_state;

static BOOL CALLBACK fixture_dialog_find(HWND candidate, LPARAM argument) {
    fixture_state* state = (fixture_state*)argument;
    wchar_t title[32];
    if (GetWindowTextW(candidate, title, sizeof(title) / sizeof(*title)) != 0 &&
        wcscmp(title, L"Users & Devices") == 0) {
        state->dialog = candidate;

        return FALSE;
    }

    return TRUE;
}

static DWORD WINAPI fixture_verify_controls(void* argument) {
    fixture_state* state = argument;
    u64 start = GetTickCount64();
    while (GetTickCount64() - start < 14000) {
        EnumThreadWindows(state->thread, fixture_dialog_find, (LPARAM)state);
        HWND dialog = state->dialog;
        HWND refresh = dialog ? GetDlgItem(dialog, OCC_ADMIN_REFRESH) : NULL;
        if (refresh && IsWindowEnabled(refresh) &&
            SendDlgItemMessageW(dialog, OCC_ADMIN_ROLE, CB_GETCOUNT, 0, 0) == 3) {
            SendDlgItemMessageW(dialog, OCC_ADMIN_ROLE, CB_SETCURSEL, 2, 0);
            SendMessageW(dialog, WM_COMMAND, MAKEWPARAM(OCC_ADMIN_ROLE, CBN_SELCHANGE), 0);
            SendDlgItemMessageW(dialog, OCC_ADMIN_DEVICE, CB_SETCURSEL, 1, 0);
            SendMessageW(dialog, WM_COMMAND, MAKEWPARAM(OCC_ADMIN_DEVICE, CBN_SELCHANGE), 0);
            wchar_t name[64];
            wchar_t username[64];
            state->verified = GetDlgItemTextW(dialog, OCC_ADMIN_ROLE_NAME, name, 64) > 0 &&
                wcscmp(name, L"Updated operators") == 0 &&
                IsDlgButtonChecked(dialog, OCC_ADMIN_EDITOR) == BST_UNCHECKED &&
                IsDlgButtonChecked(dialog, OCC_ADMIN_DEVOPS) == BST_CHECKED &&
                IsDlgButtonChecked(dialog, OCC_ADMIN_CLOUD) == BST_CHECKED &&
                GetDlgItemTextW(dialog, OCC_ADMIN_USERNAME, username, 64) > 0 &&
                wcscmp(username, L"renamed-otter-513") == 0 &&
                SendDlgItemMessageW(dialog, OCC_ADMIN_ASSIGNMENTS, LB_GETSEL, 1, 0) > 0;
            break;
        }

        Sleep(30);
    }

    if (state->dialog) {
        PostMessageW(state->dialog, WM_COMMAND, IDCANCEL, 0);
    }

    return 0;
}

int main(void) {
    fixture_state state = { .thread = GetCurrentThreadId() };
    HANDLE worker = CreateThread(NULL, 0, fixture_verify_controls, &state, 0, NULL);
    if (!worker) {
        return EXIT_FAILURE;
    }

    occ_admin_open(NULL);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    puts(state.verified ? "Native administration controls passed." : "Native administration controls failed.");

    return state.verified ? EXIT_SUCCESS : EXIT_FAILURE;
}
