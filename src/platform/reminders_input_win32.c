/*
 ** reminders_input_win32.c - 5 functions.
 ** occ_clock_seconds - Return system UTC as seconds.
 ** occ_reminder_proc - Edit a reminder in its native dialog.
 ** occ_reminder_open - Open a rule's trusted web destination in a tab.
 ** occ_reminders_action - Apply a reminder control action.
 ** occ_reminders_tick - Raise and reschedule a due reminder.
 ** See also: reminders_win32.h, workspace.rc.
 */
#include <string.h>
#include <wchar.h>
#include "reminders_win32.h"
#include "workspace_resources.h"

static u64 occ_clock_seconds(void) {
    FILETIME time;
    GetSystemTimeAsFileTime(&time);
    return (((u64)time.dwHighDateTime << 32) | time.dwLowDateTime) / 10000000u;
}

static INT_PTR CALLBACK occ_reminder_proc(HWND dialog, UINT message, WPARAM command, LPARAM arg) {
    if (message == WM_INITDIALOG) {
        occ_reminder* draft = (occ_reminder*)arg;
        SetWindowLongPtrW(dialog, DWLP_USER, arg);
        SetDlgItemTextW(dialog, OCC_FORM_TITLE, draft->title);
        SetDlgItemTextW(dialog, OCC_FORM_DETAILS, draft->target);
        SetDlgItemInt(dialog, OCC_FORM_STATUS, draft->minutes, FALSE);
        SendDlgItemMessageW(dialog, OCC_FORM_TITLE, EM_LIMITTEXT, 96, 0);
        SendDlgItemMessageW(dialog, OCC_FORM_DETAILS, EM_LIMITTEXT, 2048, 0);
        SendDlgItemMessageW(dialog, OCC_FORM_STATUS, EM_LIMITTEXT, 6, 0);
        return TRUE;
    }

    if (message != WM_COMMAND) { return FALSE; }
    if (LOWORD(command) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    if (LOWORD(command) != IDOK) { return FALSE; }

    occ_reminder* draft = (occ_reminder*)GetWindowLongPtrW(dialog, DWLP_USER);
    bool has_title = GetDlgItemTextW(dialog, OCC_FORM_TITLE, draft->title, 97) > 0;
    GetDlgItemTextW(dialog, OCC_FORM_DETAILS, draft->target, 2049);
    BOOL number = FALSE;
    u32 minutes = GetDlgItemInt(dialog, OCC_FORM_STATUS, &number, FALSE);
    bool valid_url = !draft->target[0] ||
        (!wcsncmp(draft->target, L"https://", 8) && draft->target[8]) ||
        (!wcsncmp(draft->target, L"http://", 7) && draft->target[7]);
    if (!has_title || !number || minutes < 1 || minutes > 525600 || !valid_url) {
        MessageBoxW(dialog, L"Enter a title, an interval from 1 to 525,600 minutes, and an HTTP or HTTPS link or blank.",
            L"Reminders", MB_OK | MB_ICONINFORMATION);
        return TRUE;
    }

    if (minutes != draft->minutes) { draft->deadline = 0; }
    draft->minutes = minutes;
    EndDialog(dialog, IDOK);
    return TRUE;
}

static void occ_reminder_open(occ_desktop* s, const wchar_t* url) {
    if (url && url[0]) {
        occ_view origin = s->view;
        occ_activate(s, (occ_region){{0}, OCC_ACTION_PAGE, OCC_BROWSER});
        (void)occ_browser_open(s, url, origin);
    }
}

void occ_reminders_action(occ_desktop* s, occ_region action) {
    occ_reminders* reminders = s->reminders;
    if (!reminders || s->fixture) { return; }

    if (action.action == OCC_REMINDER_DISMISS || action.action == OCC_REMINDER_DISPATCH) {
        if (action.action == OCC_REMINDER_DISPATCH) {
            occ_reminder_open(s, s->reminder_target);
        }
        s->reminder_notice[0] = L'\0';
        s->reminder_target[0] = L'\0';
        return;
    }

    size_t index = action.item;
    if (action.action == OCC_REMINDER_SAVE) {
        u64 now = occ_clock_seconds();
        for (size_t i = 0; i < reminders->count; ++i) {
            occ_reminder* rule = &reminders->rows[i];
            if (!rule->enabled) {
                rule->deadline = 0;
            } else if (!rule->deadline) {
                rule->deadline = now + 60u * rule->minutes;
            }
        }
        wcscpy(reminders->status, occ_reminders_save(reminders) ? L"Reminders saved." : L"Could not save reminders.");
        return;
    }

    if (action.action == OCC_REMINDER_ADD || action.action == OCC_REMINDER_EDIT) {
        bool new_rule = action.action == OCC_REMINDER_ADD;
        if ((new_rule && reminders->count == OCC_REMINDER_LIMIT) || (!new_rule && index >= reminders->count)) {
            return;
        }

        occ_reminder draft = new_rule ? (occ_reminder){.minutes = 60} : reminders->rows[index];
        if (DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(OCC_REMINDER_DIALOG),
            s->window, occ_reminder_proc, (LPARAM)&draft) == IDOK) {
            reminders->rows[new_rule ? reminders->count++ : index] = draft;
            reminders->saved = false;
        }

        return;
    }

    if (index >= reminders->count) { return; }
    occ_reminder* rule = &reminders->rows[index];
    if (action.action == OCC_REMINDER_OPEN) {
        occ_reminder_open(s, rule->target);
    } else if (action.action == OCC_REMINDER_TOGGLE) {
        rule->enabled = !rule->enabled;
        rule->deadline = 0;
        reminders->saved = false;
    } else if (action.action == OCC_REMINDER_REMOVE) {
        memmove(rule, rule + 1, (reminders->count - index - 1) * sizeof(*rule));
        --reminders->count;
        if (s->reminder_scroll >= reminders->count) { s->reminder_scroll = reminders->count ? reminders->count - 1 : 0; }
        reminders->saved = false;
    }
}

void occ_reminders_tick(occ_desktop* s) {
    occ_reminders* reminders = s->reminders;
    if (!reminders || !reminders->saved || s->fixture || s->reminder_notice[0]) {
        return;
    }

    u64 now = occ_clock_seconds();
    for (size_t i = 0; i < reminders->count; ++i) {
        occ_reminder* rule = &reminders->rows[i];
        if (rule->enabled && rule->deadline && rule->deadline <= now) {
            swprintf(s->reminder_notice, 128, L"Reminder · %ls", rule->title);
            wcscpy(s->reminder_target, rule->target);
            rule->deadline = now + 60u * rule->minutes;
            (void)occ_reminders_save(reminders);
            InvalidateRect(s->window, NULL, FALSE);
            return;
        }
    }
}
