/*
 ** admin_job_win32.c - 5 functions.
 ** occ_admin_work - Run one server operation without delaying dialog input.
 ** occ_admin_text - Read and encode one Windows edit field.
 ** occ_admin_roles_read - Borrow the selected assignments until the worker consumes them.
 ** occ_admin_prepare - Capture the user’s selected operation from the dialog.
 ** occ_admin_start - Start the worker with an immutable dialog input snapshot.
 ** See also: admin_dialog_win32.h, admin_dialog_win32.c.
 */
#include "admin_dialog_win32.h"

#include <stdlib.h>
#include <string.h>

static DWORD WINAPI occ_admin_work(void* argument) {
    occ_admin_dialog* state = argument;
    bool success = false;
    switch (state->action) {
        case OCC_ADMIN_REFRESH: {
            if (!state->data) {
                state->data = occupation_data_create();
            }

            LASTINPUTINFO input = { .cbSize = sizeof(input) };
            bool away = GetLastInputInfo(&input) && (u32)(GetTickCount() - input.dwTime) >= 120000u;
            (void)occupation_data_refresh(state->data, away);
            success = occupation_data_refresh_admin(state->data);
            break;
        }
        case OCC_ADMIN_ROLE_SAVE:
            success = occupation_data_save_role(state->data, *state->id ? state->id : NULL, state->name,
                state->editor, state->devops, state->cloud);
            break;
        case OCC_ADMIN_RENAME:
            success = occupation_data_rename_device(state->data, state->id, state->name);
            break;
        case OCC_ADMIN_APPROVE:
            success = occupation_data_approve_device(state->data, state->id);
            break;
        case OCC_ADMIN_ASSIGN:
            success = occupation_data_set_device_roles(state->data, state->id, state->assignments,
                state->assignment_count);
            break;
        default:
            break;
    }

    state->completed = success;
    PostMessageW(state->window, OCC_ADMIN_COMPLETE, 0, 0);

    return 0;
}

static bool occ_admin_text(HWND dialog, i32 control, char text[257]) {
    wchar_t buffer[65];
    i32 length = GetDlgItemTextW(dialog, control, buffer, (i32)(sizeof(buffer) / sizeof(*buffer)));
    return length > 0 && WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, buffer, length + 1,
        text, 257, NULL, NULL) > 0;
}

static bool occ_admin_roles_read(occ_admin_dialog* state, const occupation_admin_snapshot* admin) {
    state->assignment_count = 0;
    state->assignments = calloc(admin->role_count, sizeof(*state->assignments));
    if (!state->assignments && admin->role_count != 0) {
        return false;
    }

    for (size_t i = 0; i < admin->role_count; i++) {
        if (SendDlgItemMessageW(state->window, OCC_ADMIN_ASSIGNMENTS, LB_GETSEL, (WPARAM)i, 0) > 0) {
            state->assignments[state->assignment_count++] = admin->roles[i].id;
        }
    }

    return true;
}

static bool occ_admin_prepare(occ_admin_dialog* state, occ_admin_control action) {
    HWND dialog = state->window;
    if (action == OCC_ADMIN_REFRESH) {
        return true;
    }

    const occupation_admin_snapshot* admin = occupation_data_admin(state->data);
    if (!admin) {
        return false;
    }
    if (action == OCC_ADMIN_ROLE_SAVE) {
        if (!occ_admin_text(dialog, OCC_ADMIN_ROLE_NAME, state->name)) {
            return false;
        }

        strcpy(state->id, state->selected_role);
        state->editor = IsDlgButtonChecked(dialog, OCC_ADMIN_EDITOR) == BST_CHECKED;
        state->devops = IsDlgButtonChecked(dialog, OCC_ADMIN_DEVOPS) == BST_CHECKED;
        state->cloud = IsDlgButtonChecked(dialog, OCC_ADMIN_CLOUD) == BST_CHECKED;

        return true;
    }
    if (!*state->selected_device) {
        return false;
    }

    strcpy(state->id, state->selected_device);
    if (action == OCC_ADMIN_RENAME) {
        return occ_admin_text(dialog, OCC_ADMIN_USERNAME, state->name);
    }
    if (action == OCC_ADMIN_ASSIGN) {
        return occ_admin_roles_read(state, admin);
    }

    return action == OCC_ADMIN_APPROVE;
}

void occ_admin_start(occ_admin_dialog* state, occ_admin_control action) {
    if (state->worker || !occ_admin_prepare(state, action)) {
        SetDlgItemTextW(state->window, OCC_ADMIN_STATUS, L"Review the selected device, role, or entered name.");

        return;
    }

    state->action = action;
    state->worker = CreateThread(NULL, 0, occ_admin_work, state, 0, NULL);
    if (!state->worker) {
        free(state->assignments);
        state->assignments = NULL;
        state->assignment_count = 0;
        SetDlgItemTextW(state->window, OCC_ADMIN_STATUS, L"Could not start the workspace request.");

        return;
    }

    SetDlgItemTextW(state->window, OCC_ADMIN_STATUS,
        action == OCC_ADMIN_REFRESH ? L"Loading workspace roles…" : L"Saving workspace changes…");
    for (i32 id = OCC_ADMIN_ROLE; id <= OCC_ADMIN_REFRESH; id++) {
        EnableWindow(GetDlgItem(state->window, id), FALSE);
    }
}
