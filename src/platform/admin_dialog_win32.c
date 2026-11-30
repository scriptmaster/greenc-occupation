/*
 ** admin_dialog_win32.c - 5 functions.
 ** occ_admin_join - Finish the worker and release its borrowed input list.
 ** occ_admin_close - Close safely after any outstanding request finishes.
 ** occ_admin_command - Handle control notifications between requests.
 ** occ_admin_window_proc - Route dialog messages to its owned state.
 ** occ_admin_open - Manage workspace roles and devices in a modal window.
 ** See also: admin_dialog_win32.h, admin_controls_win32.c.
 */
#include "admin_dialog_win32.h"

#include <stdlib.h>

#pragma pack(push, 2)
typedef struct {
    DLGTEMPLATE dialog;
    WORD menu;
    WORD window_class;
    wchar_t title[16];
} occ_admin_template;
#pragma pack(pop)

static void occ_admin_join(occ_admin_dialog* state) {
    if (state->worker) {
        WaitForSingleObject(state->worker, INFINITE);
        CloseHandle(state->worker);
        state->worker = NULL;
    }

    free(state->assignments);
    state->assignments = NULL;
    state->assignment_count = 0;
}

static void occ_admin_close(occ_admin_dialog* state) {
    if (state->worker) {
        state->closing = true;
        SetDlgItemTextW(state->window, OCC_ADMIN_STATUS, L"Finishing the workspace request…");
    } else {
        EndDialog(state->window, IDCANCEL);
    }
}

static INT_PTR occ_admin_command(occ_admin_dialog* state, WPARAM parameter) {
    WORD control = LOWORD(parameter);
    WORD notification = HIWORD(parameter);
    if (control == IDCANCEL) {
        occ_admin_close(state);

        return TRUE;
    }
    if (state->worker) {
        return TRUE;
    }
    if (control == OCC_ADMIN_ROLE && notification == CBN_SELCHANGE) {
        occ_admin_role_fields(state);

        return TRUE;
    }
    if (control == OCC_ADMIN_DEVICE && notification == CBN_SELCHANGE) {
        occ_admin_device_fields(state);

        return TRUE;
    }
    if (notification == BN_CLICKED &&
        (control == OCC_ADMIN_ROLE_SAVE || control == OCC_ADMIN_RENAME || control == OCC_ADMIN_APPROVE ||
         control == OCC_ADMIN_ASSIGN || control == OCC_ADMIN_REFRESH)) {
        occ_admin_start(state, (occ_admin_control)control);

        return TRUE;
    }

    return FALSE;
}

static INT_PTR CALLBACK occ_admin_window_proc(HWND dialog, UINT message, WPARAM parameter, LPARAM payload) {
    if (message == WM_INITDIALOG) {
        occ_admin_dialog* state = (occ_admin_dialog*)payload;
        SetWindowLongPtrW(dialog, DWLP_USER, (LONG_PTR)state);
        state->window = dialog;
        if (occ_admin_construct(dialog)) {
            occ_admin_start(state, OCC_ADMIN_REFRESH);
        } else {
            EndDialog(dialog, -1);
        }

        return TRUE;
    }

    occ_admin_dialog* state = (occ_admin_dialog*)GetWindowLongPtrW(dialog, DWLP_USER);
    if (!state) {
        return FALSE;
    }
    if (message == OCC_ADMIN_COMPLETE) {
        occ_admin_join(state);
        if (state->closing) {
            EndDialog(dialog, IDCANCEL);
        } else {
            occ_admin_fill(state);
            SetDlgItemTextW(dialog, OCC_ADMIN_STATUS, state->completed
                ? (state->action == OCC_ADMIN_REFRESH ? L"Workspace catalog loaded." : L"Workspace changes saved.")
                : L"The server could not complete the request.");
        }

        return TRUE;
    }
    if (message == WM_CLOSE) {
        occ_admin_close(state);

        return TRUE;
    }
    if (message == WM_COMMAND) {
        return occ_admin_command(state, parameter);
    }

    return FALSE;
}

void occ_admin_open(HWND owner) {
    _Alignas(DWORD) occ_admin_template form = {
        .dialog = {
            .style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU,
            .cx = 490,
            .cy = 294
        },
        .title = L"Users & Devices"
    };
    occ_admin_dialog state = {0};
    INT_PTR result = DialogBoxIndirectParamW(GetModuleHandleW(NULL), &form.dialog, owner, occ_admin_window_proc,
        (LPARAM)&state);
    occ_admin_join(&state);
    occupation_data_destroy(state.data);
    if (result == -1) {
        MessageBoxW(owner, L"Could not open Users & Devices.", L"Occupation", MB_OK | MB_ICONERROR);
    }
}
