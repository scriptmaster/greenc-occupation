/*
 ** admin_controls_win32.c - 5 functions.
 ** admin_control - Create one standard Windows control with the dialog font.
 ** occ_admin_construct - Lay out the independent role and device panels.
 ** occ_admin_role_fields - Display the selected role and its permissions.
 ** occ_admin_device_fields - Display the selected device and assigned role IDs.
 ** occ_admin_fill - Populate lists from the latest administrator catalog.
 ** See also: admin_dialog_win32.h, admin_job_win32.c.
 */
#include "admin_dialog_win32.h"
#include "workspace_win32.h"

#include <string.h>
#include <wchar.h>

static HWND admin_control(HWND parent, const wchar_t* type, const wchar_t* label, DWORD style,
    i32 x, i32 y, i32 width, i32 height, occ_admin_control id) {
    HWND child = CreateWindowExW(0, type, label, WS_VISIBLE | WS_CHILD | style,
        x, y, width, height, parent, (HMENU)(UINT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (child) {
        SendMessageW(child, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    }

    return child;
}

bool occ_admin_construct(HWND dialog) {
    RECT bounds;
    if (!GetClientRect(dialog, &bounds) || bounds.right < 570 || bounds.bottom < 340) {
        return false;
    }

    i32 left = 18;
    i32 width = (bounds.right - 54) / 2;
    i32 right = left + width + 18;
    i32 button_top = bounds.bottom - 47;
    i32 list_height = button_top - 246;
    DWORD combo = CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL;
    DWORD edit = WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP;
    DWORD checkbox = BS_AUTOCHECKBOX | WS_TABSTOP;
    HWND controls[] = {
        admin_control(dialog, L"STATIC", L"Roles", 0, left, 18, width, 20, 0),
        admin_control(dialog, L"COMBOBOX", L"", combo, left, 43, width, 200, OCC_ADMIN_ROLE),
        admin_control(dialog, L"STATIC", L"Role name", 0, left, 79, width, 20, 0),
        admin_control(dialog, L"EDIT", L"", edit, left, 102, width, 25, OCC_ADMIN_ROLE_NAME),
        admin_control(dialog, L"BUTTON", L"Editor", checkbox, left, 140, width, 24, OCC_ADMIN_EDITOR),
        admin_control(dialog, L"BUTTON", L"DevOps SSH", checkbox, left, 169, width, 24, OCC_ADMIN_DEVOPS),
        admin_control(dialog, L"BUTTON", L"Azure Cloud", checkbox, left, 198, width, 24, OCC_ADMIN_CLOUD),
        admin_control(dialog, L"BUTTON", L"Save role", WS_TABSTOP, left, 237, 110, 30, OCC_ADMIN_ROLE_SAVE),
        admin_control(dialog, L"STATIC", L"Users and devices", 0, right, 18, width, 20, 0),
        admin_control(dialog, L"COMBOBOX", L"", combo, right, 43, width, 200, OCC_ADMIN_DEVICE),
        admin_control(dialog, L"STATIC", L"Username", 0, right, 79, width, 20, 0),
        admin_control(dialog, L"EDIT", L"", edit, right, 102, width, 25, OCC_ADMIN_USERNAME),
        admin_control(dialog, L"BUTTON", L"Assign username", WS_TABSTOP, right, 139, 122, 29, OCC_ADMIN_RENAME),
        admin_control(dialog, L"BUTTON", L"Approve device", WS_TABSTOP, right + 130, 139, 114, 29, OCC_ADMIN_APPROVE),
        admin_control(dialog, L"STATIC", L"Assigned roles", 0, right, 178, width, 20, 0),
        admin_control(dialog, L"LISTBOX", L"", LBS_MULTIPLESEL | LBS_NOINTEGRALHEIGHT | WS_TABSTOP | WS_BORDER | WS_VSCROLL,
            right, 199, width, list_height, OCC_ADMIN_ASSIGNMENTS),
        admin_control(dialog, L"BUTTON", L"Save assigned roles", WS_TABSTOP,
            right, 206 + list_height, 136, 29, OCC_ADMIN_ASSIGN),
        admin_control(dialog, L"BUTTON", L"Refresh", WS_TABSTOP, left, button_top, 85, 28, OCC_ADMIN_REFRESH),
        admin_control(dialog, L"STATIC", L"Loading workspace roles…", SS_PATHELLIPSIS,
            left + 98, button_top + 7, bounds.right - 226, 22, OCC_ADMIN_STATUS),
        admin_control(dialog, L"BUTTON", L"Close", WS_TABSTOP, bounds.right - 95, button_top, 78, 28, IDCANCEL),
    };
    SendDlgItemMessageW(dialog, OCC_ADMIN_ROLE_NAME, EM_SETLIMITTEXT, 64, 0);
    SendDlgItemMessageW(dialog, OCC_ADMIN_USERNAME, EM_SETLIMITTEXT, 48, 0);
    for (size_t i = 0; i < sizeof(controls) / sizeof(*controls); i++) {
        if (!controls[i]) {
            return false;
        }
    }

    return true;
}

void occ_admin_role_fields(occ_admin_dialog* state) {
    HWND dialog = state->window;
    const occupation_admin_snapshot* admin = occupation_data_admin(state->data);
    LRESULT index = SendDlgItemMessageW(dialog, OCC_ADMIN_ROLE, CB_GETCURSEL, 0, 0);
    const occupation_role* role = admin && index > 0 && (size_t)index <= admin->role_count
        ? &admin->roles[index - 1] : NULL;
    wchar_t name[257] = {0};
    state->selected_role[0] = '\0';
    if (role) {
        occ_wide(name, (i32)(sizeof(name) / sizeof(*name)), role->name);
        if (strlen(role->id) < sizeof(state->selected_role)) {
            strcpy(state->selected_role, role->id);
        }
    }

    SetDlgItemTextW(dialog, OCC_ADMIN_ROLE_NAME, name);
    CheckDlgButton(dialog, OCC_ADMIN_EDITOR, role && role->editor ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, OCC_ADMIN_DEVOPS, role && role->devops ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dialog, OCC_ADMIN_CLOUD, role && role->cloud ? BST_CHECKED : BST_UNCHECKED);
    SetDlgItemTextW(dialog, OCC_ADMIN_ROLE_SAVE, role ? L"Save role" : L"Create role");
    bool editable = admin && (!role || !role->built_in);
    for (i32 id = OCC_ADMIN_ROLE_NAME; id <= OCC_ADMIN_ROLE_SAVE; id++) {
        EnableWindow(GetDlgItem(dialog, id), editable);
    }
}

void occ_admin_device_fields(occ_admin_dialog* state) {
    HWND dialog = state->window;
    const occupation_admin_snapshot* admin = occupation_data_admin(state->data);
    LRESULT index = SendDlgItemMessageW(dialog, OCC_ADMIN_DEVICE, CB_GETCURSEL, 0, 0);
    const occupation_device* device = admin && index >= 0 && (size_t)index < admin->device_count
        ? &admin->devices[index] : NULL;
    wchar_t name[49] = {0};
    state->selected_device[0] = '\0';
    if (device) {
        occ_wide(name, (i32)(sizeof(name) / sizeof(*name)), device->profile.username);
        strcpy(state->selected_device, device->profile.id);
    }

    SetDlgItemTextW(dialog, OCC_ADMIN_USERNAME, name);
    SendDlgItemMessageW(dialog, OCC_ADMIN_ASSIGNMENTS, LB_SETSEL, FALSE, -1);
    if (device) {
        for (size_t i = 0; i < admin->role_count; i++) {
            for (size_t role = 0; role < device->role_count; role++) {
                if (strcmp(admin->roles[i].id, device->role_ids[role]) == 0) {
                    SendDlgItemMessageW(dialog, OCC_ADMIN_ASSIGNMENTS, LB_SETSEL, TRUE, (LPARAM)i);
                    break;
                }
            }
        }
    }

    for (i32 id = OCC_ADMIN_USERNAME; id <= OCC_ADMIN_ASSIGN; id++) {
        EnableWindow(GetDlgItem(dialog, id), device && (id != OCC_ADMIN_APPROVE || !device->profile.approved));
    }
}

void occ_admin_fill(occ_admin_dialog* state) {
    HWND dialog = state->window;
    const occupation_admin_snapshot* admin = occupation_data_admin(state->data);
    size_t selected_role = 0;
    size_t selected_device = 0;
    SendDlgItemMessageW(dialog, OCC_ADMIN_ROLE, CB_RESETCONTENT, 0, 0);
    SendDlgItemMessageW(dialog, OCC_ADMIN_DEVICE, CB_RESETCONTENT, 0, 0);
    SendDlgItemMessageW(dialog, OCC_ADMIN_ASSIGNMENTS, LB_RESETCONTENT, 0, 0);
    if (admin) {
        SendDlgItemMessageW(dialog, OCC_ADMIN_ROLE, CB_ADDSTRING, 0, (LPARAM)L"New role");
        for (size_t i = 0; i < admin->role_count; i++) {
            if (strcmp(admin->roles[i].id, state->selected_role) == 0) {
                selected_role = i + 1;
            }

            wchar_t role[257];
            occ_wide(role, (i32)(sizeof(role) / sizeof(*role)), admin->roles[i].name);
            SendDlgItemMessageW(dialog, OCC_ADMIN_ROLE, CB_ADDSTRING, 0, (LPARAM)role);
            SendDlgItemMessageW(dialog, OCC_ADMIN_ASSIGNMENTS, LB_ADDSTRING, 0, (LPARAM)role);
        }
        for (size_t i = 0; i < admin->device_count; i++) {
            wchar_t display[513];
            wchar_t username[49];
            wchar_t label[570];
            const occupation_profile* profile = &admin->devices[i].profile;
            if (strcmp(profile->id, state->selected_device) == 0) {
                selected_device = i;
            }

            occ_wide(display, (i32)(sizeof(display) / sizeof(*display)), profile->display_name);
            occ_wide(username, (i32)(sizeof(username) / sizeof(*username)), profile->username);
            swprintf(label, sizeof(label) / sizeof(*label), L"%ls · %ls", display, username);
            SendDlgItemMessageW(dialog, OCC_ADMIN_DEVICE, CB_ADDSTRING, 0, (LPARAM)label);
        }

        SendDlgItemMessageW(dialog, OCC_ADMIN_ROLE, CB_SETCURSEL, (WPARAM)selected_role, 0);
        SendDlgItemMessageW(dialog, OCC_ADMIN_DEVICE, CB_SETCURSEL, (WPARAM)selected_device, 0);
    }

    EnableWindow(GetDlgItem(dialog, OCC_ADMIN_ROLE), admin != NULL);
    EnableWindow(GetDlgItem(dialog, OCC_ADMIN_DEVICE), admin && admin->device_count != 0);
    EnableWindow(GetDlgItem(dialog, OCC_ADMIN_REFRESH), TRUE);
    occ_admin_role_fields(state);
    occ_admin_device_fields(state);
}
