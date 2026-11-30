/*
 ** workspace_input_win32.c - 5 functions.
 ** occ_switch - Navigate to a different workspace tab.
 ** occ_task - Borrow one current task for click or drop handling.
 ** occ_save_view - Capture workspace pixel contents to a file selected by the user.
 ** occ_activate - Apply a clicked workspace control.
 ** occ_pointer - Begin, move, finish or cancel a board gesture.
 ** See also: desktop_win32.h, workspace_sync_win32.c.
 */
#include <windows.h>
#include <commdlg.h>
#include <stdlib.h>
#include <wchar.h>
#include "desktop_win32.h"
#include "reminders_win32.h"
#include "occupation_admin_win32.h"
#include "developer_win32.h"
#include "engage_channels_win32.h"
#include "occupation_mail.h"
#include "capture_live_win32.h"

static void occ_switch(occ_desktop* s, occ_view next) {
    if (next >= OCC_VIEW_COUNT || s->view == next) { return; }
    if (s->view == OCC_DOCS && s->docs && !occ_docs_save_pending(s->docs)) { return; }

    s->previous = s->view;
    s->view = next;
    if (next == OCC_BROWSER && !s->tab_count) { (void)occ_browser_open(s, NULL, OCC_BROWSER); }
    if (next == OCC_CALLS) { occ_calls_show(s); }
    if (s->docs) { occ_docs_visibility(s->docs, next == OCC_DOCS); }
    occ_browser_visibility(s);
    occ_calls_visibility(s);
    occ_editor_layout(s);
    occ_engage_update(s);
}

static const occupation_task* occ_task(occ_desktop* s, size_t index) {
    const occupation_task_snapshot* board = s->fixture ? occ_fixture_board() : NULL;
#ifdef OCC_WITH_DATA
    if (!s->fixture && s->snapshot) { board = occupation_data_tasks(s->snapshot); }
#endif
    return board && index < board->item_count ? &board->items[index] : NULL;
}

static void occ_save_view(occ_desktop* s) {
    wchar_t output[MAX_PATH] = L"occupation.bmp";
    OPENFILENAMEW dialog = {0};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = s->window;
    dialog.lpstrFilter = L"Bitmap image (*.bmp)\0*.bmp\0";
    dialog.lpstrFile = output;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = L"bmp";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    RECT bounds;
    if (GetSaveFileNameW(&dialog) && GetClientRect(s->window, &bounds)) {
        if (!occ_capture_active(s, output, bounds.right, bounds.bottom)) {
            MessageBoxW(s->window, L"Could not save the workspace image.", L"Occupation", MB_OK | MB_ICONERROR);
        }
    }
}

void occ_activate(occ_desktop* s, occ_region action) {
    switch (action.action) {
        case OCC_ACTION_PAGE: occ_switch(s, (occ_view)action.item); break;
        case OCC_ACTION_BACK: occ_switch(s, s->previous); break;
        case OCC_ACTION_TASK_VIEW: s->task_view = action.item; s->task_scroll = 0; break;
        case OCC_ACTION_NEW_TASK: occ_task_form(s, NULL); break;
        case OCC_ACTION_PROFILE: occ_profile_form(s); break;
        case OCC_ACTION_POPUP_SETTING: (void)occ_browser_popup_policy(s, true); break;
        case OCC_ACTION_ADMIN:
            if (!s->syncing && s->online) { occ_admin_open(s->window); occ_sync(s, NULL, NULL); }
            break;
        case OCC_ACTION_EDITOR:
            if (s->view == OCC_EDITOR && s->snapshot) {
                const occupation_profile* profile = occupation_data_profile(s->snapshot);
                if (profile && profile->approved && profile->editor) { occ_editor_open(s); }
            }
            break;
        case OCC_ACTION_AZURE:
            if (s->view == OCC_CLOUD && s->snapshot) {
                const occupation_profile* profile = occupation_data_profile(s->snapshot);
                if (profile && profile->approved && profile->cloud && s->devops_resources.azure_url[0]) {
                    occ_switch(s, OCC_BROWSER);
                    (void)occ_browser_open(s, s->devops_resources.azure_url, OCC_CLOUD);
                }
            }
            break;
        case OCC_ACTION_SHELL:
            if (!s->devops_shell && s->view == OCC_CLOUD && s->snapshot &&
                action.item < s->devops_resources.target_count) {
                s->devops_shell = occ_devops_shell_start(s->snapshot, &s->devops_resources, action.item);
                if (s->devops_shell) {
                    occ_devops_console(s->window, s->devops_shell);
                    occ_devops_shell_destroy(s->devops_shell);
                    s->devops_shell = NULL;
                } else {
                    MessageBoxW(s->window, L"The approved shell could not be opened.", L"DevOps", MB_OK);
                }
            }
            break;
        case OCC_ACTION_REFRESH: s->feedback[0] = L'\0'; occ_sync(s, NULL, NULL); break;
        case OCC_ACTION_SIZE:
            if (action.item < 3) {
                s->control = action.item;
                occ_browser_visibility(s);
                occ_calls_visibility(s);
            }
            occ_calls_update(s);
            break;
        case OCC_ACTION_FONT:
            if (action.item < 3) { s->font = action.item; }
            occ_calls_update(s);
            break;
        case OCC_ACTION_THEME: s->dark = !s->dark; occ_calls_update(s); break;
        case OCC_ACTION_CAPTURE: occ_save_view(s); break;
        case OCC_ACTION_GMAIL:
            occ_switch(s, OCC_BROWSER);
            (void)occ_browser_open(s, L"https://mail.google.com/", OCC_ENGAGE);
            break;
        case OCC_ACTION_ENGAGE:
            if (action.item < 5) { s->engage = action.item; occ_engage_update(s); }
            break;
        case OCC_ACTION_TASK: occ_task_form(s, occ_task(s, action.item)); break;
        case OCC_ACTION_BROWSER_TAB:
        case OCC_ACTION_BROWSER_ADD:
        case OCC_ACTION_BROWSER_CLOSE:
        case OCC_ACTION_NAVIGATE:
        case OCC_ACTION_BROWSER_BACK:
        case OCC_ACTION_BROWSER_FORWARD:
        case OCC_ACTION_CLEAR_PASSWORDS:
            occ_browser_action(s, action);
            break;
        case OCC_ACTION_UPDATE:
            MessageBoxW(s->window, L"This preview has a separate native build and release path.",
                L"Occupation", MB_OK | MB_ICONINFORMATION);
            break;
        default:
            if (action.action >= OCC_MAIL_ACTION_FIRST && action.action <= OCC_MAIL_ACTION_LAST) {
                occ_mail_action(s, s->mail, action);
            } else if (action.action >= OCC_REMINDER_EDIT && action.action <= OCC_REMINDER_DISPATCH) {
                occ_reminders_action(s, action);
            }
            break;
    }

    InvalidateRect(s->window, NULL, FALSE);
}

void occ_pointer(occ_desktop* s, UINT message, i32 x, i32 y) {
    if (message == WM_LBUTTONDOWN) {
        if (s->view == OCC_DOCS && s->docs && occ_docs_click(s->docs, x, y)) { return; }
        for (size_t i = s->region_count; i > 0; --i) {
            occ_region region = s->regions[i - 1];
            if (occ_contains(region.bounds, x, y)) {
                SetFocus(s->window);
                s->pressed = region;
                s->down = (POINT){x, y};
                SetCapture(s->window);
                break;
            }
        }
    } else if (message == WM_MOUSEMOVE && s->pressed.action == OCC_ACTION_TASK &&
        s->task_view == 0 && (s->online || s->fixture) && !s->syncing) {
        i32 dx = x - s->down.x;
        i32 dy = y - s->down.y;
        if (!s->dragging && abs(dx) < GetSystemMetrics(SM_CXDRAG) && abs(dy) < GetSystemMetrics(SM_CYDRAG)) {
            return;
        }

        s->dragging = true;
        occ_rect source = s->pressed.bounds;
        s->ghost = OCC_RECT(source.left + dx, source.top + dy, source.right + dx, source.bottom + dy);
        s->drop_lane = SIZE_MAX;
        RECT client;
        const i32 deltas[] = {-8, 0, 12};
        if (GetClientRect(s->window, &client)) {
            const occupation_task* task = occ_task(s, s->pressed.item);
            for (size_t lane = 0; lane < 5; ++lane) {
                if (task && lane != occ_sprint_status(task->status) &&
                    occ_contains(occ_lane_bounds(client.right, client.bottom, deltas[s->control], lane), x, y)) {
                    s->drop_lane = lane;
                }
            }
        }

        InvalidateRect(s->window, NULL, FALSE);
    } else if (message == WM_LBUTTONUP || message == WM_CAPTURECHANGED || message == WM_CANCELMODE) {
        occ_region down = s->pressed;
        bool was_dragging = s->dragging;
        size_t lane = s->drop_lane;
        s->pressed.action = 0;
        s->dragging = false;
        s->drop_lane = SIZE_MAX;
        if (message != WM_CAPTURECHANGED && GetCapture() == s->window) { ReleaseCapture(); }

        if (message == WM_LBUTTONUP) {
            if (was_dragging && lane < 5) {
                const occupation_task* task = occ_task(s, down.item);
                if (task) { occ_sync(s, task->id, occ_status_code(lane)); }
            } else if (!was_dragging && down.action && occ_contains(down.bounds, x, y)) {
                occ_activate(s, down);
            }
        }

        if (was_dragging) { InvalidateRect(s->window, NULL, FALSE); }
    }
}
