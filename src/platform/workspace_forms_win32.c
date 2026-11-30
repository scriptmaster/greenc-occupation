/*
 ** workspace_forms_win32.c - 5 functions.
 ** occ_input_utf8 - Copy one validated control value into its request buffer.
 ** occ_form_initialize - Fill a task or profile form.
 ** occ_form_proc - Process save and close commands for the forms.
 ** occ_task_form - Read or edit a workspace task.
 ** occ_profile_form - Edit workspace profile fields.
 ** See also: desktop_win32.h, workspace.rc.
 */
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "desktop_win32.h"
#include "workspace_resources.h"

typedef struct {
    const occupation_task* task;
    const occupation_profile* profile;
    occ_request request;
    bool editable, profile_mode;
} occ_form;

static bool occ_input_utf8(HWND dialog, i32 id, char* bytes, i32 byte_limit) {
    HWND control = GetDlgItem(dialog, id);
    i32 length = GetWindowTextLengthW(control);
    if (length < 0 || length >= byte_limit) { return false; }
    wchar_t* text = calloc((size_t)length + 1, sizeof(*text));
    if (!text) { return false; }

    GetWindowTextW(control, text, length + 1);
    bool ok = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1,
        bytes, byte_limit, NULL, NULL) > 0;
    free(text);
    return ok;
}

static void occ_form_initialize(HWND dialog, occ_form* form) {
    if (form->profile_mode) {
        wchar_t text[520];
        occ_wide(text, 520, form->profile->display_name);
        SetDlgItemTextW(dialog, OCC_FORM_TITLE, text);
        occ_wide(text, 520, form->profile->email);
        SetDlgItemTextW(dialog, OCC_FORM_DETAILS, text);
        SendDlgItemMessageW(dialog, OCC_FORM_TITLE, EM_LIMITTEXT, 128, 0);
        SendDlgItemMessageW(dialog, OCC_FORM_DETAILS, EM_LIMITTEXT, 254, 0);
        return;
    }

    const wchar_t* names[] = {L"To Do", L"In Progress", L"In Review", L"Closed", L"Deferred"};
    for (size_t i = 0; i < 5; ++i) {
        SendDlgItemMessageW(dialog, OCC_FORM_STATUS, CB_ADDSTRING, 0, (LPARAM)names[i]);
    }

    SendDlgItemMessageW(dialog, OCC_FORM_TITLE, EM_LIMITTEXT, 200, 0);
    SendDlgItemMessageW(dialog, OCC_FORM_DETAILS, EM_LIMITTEXT, 8000, 0);
    size_t lane = form->task ? occ_sprint_status(form->task->status) : 0;
    SendDlgItemMessageW(dialog, OCC_FORM_STATUS, CB_SETCURSEL, lane < 5 ? lane : 0, 0);
    EnableWindow(GetDlgItem(dialog, OCC_FORM_STATUS), form->editable && form->task != NULL);
    CheckDlgButton(dialog, OCC_FORM_BACKLOG, form->request.backlog ? BST_UNCHECKED : BST_CHECKED);
    EnableWindow(GetDlgItem(dialog, OCC_FORM_BACKLOG), form->editable);
    if (form->task) {
        wchar_t text[8001];
        occ_wide(text, 8001, form->task->title);
        SetDlgItemTextW(dialog, OCC_FORM_TITLE, text);
        occ_wide(text, 8001, form->task->description);
        SetDlgItemTextW(dialog, OCC_FORM_DETAILS, text);
    } else {
        SetWindowTextW(dialog, L"New task");
    }

    if (!form->editable) {
        SendDlgItemMessageW(dialog, OCC_FORM_TITLE, EM_SETREADONLY, TRUE, 0);
        SendDlgItemMessageW(dialog, OCC_FORM_DETAILS, EM_SETREADONLY, TRUE, 0);
        ShowWindow(GetDlgItem(dialog, IDOK), SW_HIDE);
    }
}

static INT_PTR CALLBACK occ_form_proc(HWND dialog, UINT message, WPARAM command, LPARAM arg) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, arg);
        occ_form_initialize(dialog, (occ_form*)arg);
        return TRUE;
    }

    if (message != WM_COMMAND) { return FALSE; }
    if (LOWORD(command) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    occ_form* form = (occ_form*)GetWindowLongPtrW(dialog, DWLP_USER);
    if (LOWORD(command) != IDOK || !form || !form->editable) { return FALSE; }

    occ_request* request = &form->request;
    if (!occ_input_utf8(dialog, OCC_FORM_TITLE, request->title, (i32)sizeof(request->title)) ||
        !occ_input_utf8(dialog, OCC_FORM_DETAILS, request->details, (i32)sizeof(request->details)) ||
        (!form->profile_mode && !request->title[0])) {
        MessageBoxW(dialog, L"Enter a valid title and check the length of the fields.", L"Occupation", MB_OK);
        return TRUE;
    }

    if (!form->profile_mode) {
        LRESULT selection = SendDlgItemMessageW(dialog, OCC_FORM_STATUS, CB_GETCURSEL, 0, 0);
        const char* code = selection >= 0 ? occ_status_code((size_t)selection) : NULL;
        if (!code) { return TRUE; }
        strcpy(request->status, code);
        request->backlog = IsDlgButtonChecked(dialog, OCC_FORM_BACKLOG) != BST_CHECKED;
    }

    EndDialog(dialog, IDOK);
    return TRUE;
}

void occ_task_form(occ_desktop* s, const occupation_task* task) {
    bool editable = s->online && !s->fixture && !s->syncing;
    if (!task && !editable) { return; }
    occ_form form = {.task = task, .editable = editable};
    form.request.operation = task ? OCC_SAVE_EDIT : OCC_SAVE_CREATE;
    form.request.backlog = task ? task->sprint_id == NULL : s->task_view == 1;
    if (task) {
        if (strlen(task->id) >= sizeof(form.request.task)) { return; }
        strcpy(form.request.task, task->id);
    }

    if (DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(OCC_TASK_DIALOG),
        s->window, occ_form_proc, (LPARAM)&form) == IDOK) {
        occ_sync_request(s, &form.request);
    }
}

void occ_profile_form(occ_desktop* s) {
#ifdef OCC_WITH_DATA
    if (!s->online || s->syncing || !s->snapshot) { return; }
    const occupation_profile* profile = occupation_data_profile(s->snapshot);
    if (!profile) { return; }
    occ_form form = {.profile = profile, .editable = true, .profile_mode = true};
    form.request.operation = OCC_SAVE_PROFILE;
    if (DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(OCC_PROFILE_DIALOG),
        s->window, occ_form_proc, (LPARAM)&form) == IDOK) {
        occ_sync_request(s, &form.request);
    }
#else
    (void)s;
#endif
}
