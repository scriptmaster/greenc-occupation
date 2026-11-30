/*
 ** workspace_win32.c - 5 functions.
 ** occ_address_keys - Route Enter in the address editor.
 ** occ_workspace_create - Set up owned native controls.
 ** occ_workspace_paint - Present the application renderer to a window.
 ** occ_workspace_proc - Dispatch Windows input and lifecycle events.
 ** occ_workspace_release - Release screen resources before destroying the window.
 ** See also: desktop_win32.h, startup_win32.c.
 */
#include <windows.h>
#include <commctrl.h>
#include <windowsx.h>
#include "desktop_win32.h"
#include "reminders_win32.h"
#include "developer_win32.h"
#include "engage_channels_win32.h"
#include "occupation_mail.h"

static LRESULT CALLBACK occ_address_keys(HWND control, UINT message, WPARAM key, LPARAM arg,
    UINT_PTR subclass, DWORD_PTR context) {
    (void)subclass;
    occ_desktop* s = (occ_desktop*)context;
    if (message == WM_KEYDOWN && key == VK_RETURN) {
        SendMessageW(s->window, OCC_NAVIGATE, 0, 0);
        return 0;
    }

    return DefSubclassProc(control, message, key, arg);
}

static bool occ_workspace_create(occ_desktop* s) {
    s->docs = occ_docs_create(s->window, s->path, s->fixture);
    s->reminders = occ_reminders_create(s->path, s->fixture);
    s->mail = occ_mail_create(s->path, s->fixture);
    s->address = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 0, 0, s->window, NULL, GetModuleHandleW(NULL), NULL);
    if (!s->docs || !s->address) { return false; }
    if (s->timesheet_fixture) { occ_docs_fixture_page(s->docs, true); }

    s->edit_font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    s->address_light = CreateSolidBrush(occ_colors(false).surface);
    s->address_dark = CreateSolidBrush(occ_colors(true).surface);
    SendMessageW(s->address, WM_SETFONT, (WPARAM)s->edit_font, TRUE);
    SendMessageW(s->address, EM_SETLIMITTEXT, 2048, 0);
    SetWindowSubclass(s->address, occ_address_keys, 1, (DWORD_PTR)s);
    occ_docs_visibility(s->docs, s->view == OCC_DOCS);
    if (s->view == OCC_BROWSER) {
        (void)occ_browser_open(s, NULL, OCC_BROWSER);
        if (s->fixture) {
            (void)occ_browser_open(s, s->dark ? NULL : L"https://occupation.test/index.html", OCC_BROWSER);
            if (!s->dark) { wcscpy(s->browser_notice, L"Blocked a popup."); }
        }
    }
    return true;
}

static void occ_workspace_paint(occ_desktop* s, HDC target) {
    RECT area;
    if (!GetClientRect(s->window, &area)) { return; }
    void* pixels = NULL;
    HBITMAP frame = occ_surface(s, area.right, area.bottom, &pixels);
    if (!frame) { return; }

    HDC memory = CreateCompatibleDC(target);
    if (memory) {
        HGDIOBJ old = SelectObject(memory, frame);
        BitBlt(target, 0, 0, area.right, area.bottom, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        DeleteDC(memory);
    }

    DeleteObject(frame);
}

static void occ_workspace_release(occ_desktop* s) {
    occ_browser_shutdown(s);
    occ_calls_shutdown(s);
    occ_editor_close(s);
    occ_engage_close(s);
    if (s->devops_shell) { occ_devops_shell_revalidate(s->devops_shell, NULL); }
    if (s->docs) { occ_docs_destroy(s->docs); }
    s->docs = NULL;
    occ_reminders_destroy(s->reminders);
    s->reminders = NULL;
    occ_mail_destroy(s->mail);
    s->mail = NULL;
    if (s->address && IsWindow(s->address)) { DestroyWindow(s->address); }
    s->address = NULL;
    if (s->edit_font) { DeleteObject(s->edit_font); }
    if (s->address_light) { DeleteObject(s->address_light); }
    if (s->address_dark) { DeleteObject(s->address_dark); }
    s->edit_font = NULL;
}

LRESULT CALLBACK occ_workspace_proc(HWND window, UINT message, WPARAM key, LPARAM arg) {
    occ_desktop* s = (occ_desktop*)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        s = ((const CREATESTRUCTW*)arg)->lpCreateParams;
        s->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)s);
    }

    if (!s) { return DefWindowProcW(window, message, key, arg); }
    switch (message) {
        case WM_CREATE: return occ_workspace_create(s) ? 0 : -1;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            HDC target = BeginPaint(window, &paint);
            occ_workspace_paint(s, target);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_SIZE:
            occ_browser_visibility(s);
            occ_calls_visibility(s);
            occ_editor_layout(s);
            occ_engage_update(s);
            InvalidateRect(window, NULL, FALSE);
            return 0;
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_MOUSEMOVE:
            occ_pointer(s, message, GET_X_LPARAM(arg), GET_Y_LPARAM(arg));
            return 0;
        case WM_CAPTURECHANGED: case WM_CANCELMODE:
            occ_pointer(s, message, 0, 0);
            return 0;
        case WM_MOUSEWHEEL: {
            POINT cursor = {GET_X_LPARAM(arg), GET_Y_LPARAM(arg)};
            ScreenToClient(window, &cursor);
            i32 wheel = GET_WHEEL_DELTA_WPARAM(key);
            if (s->view == OCC_TASKS && !s->dragging) {
                i32 next = s->task_scroll - wheel / WHEEL_DELTA;
                s->task_scroll = next < 0 ? 0 : next > 5000 ? 5000 : next;
                InvalidateRect(window, NULL, FALSE);
            } else if (s->view == OCC_DOCS && s->docs) {
                (void)occ_docs_wheel(s->docs, cursor.x, cursor.y, wheel);
            } else if (s->view == OCC_ENGAGE && s->engage == 4 && s->reminders) {
                i32 next = (i32)s->reminder_scroll - wheel / WHEEL_DELTA;
                if (next >= 0 && (size_t)next < s->reminders->count) {
                    s->reminder_scroll = (size_t)next;
                    InvalidateRect(window, NULL, FALSE);
                }
            }

            return 0;
        }
        case WM_KEYDOWN:
            if (key == VK_ESCAPE && s->pressed.action) {
                occ_pointer(s, WM_CANCELMODE, 0, 0);
                return 0;
            }
            if (key == 'L' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                occ_activate(s, (occ_region){{0}, OCC_ACTION_PAGE, OCC_BROWSER});
                SetFocus(s->address);
                SendMessageW(s->address, EM_SETSEL, 0, -1);
                return 0;
            }
            break;
        case WM_COMMAND:
            if (s->docs && occ_docs_command(s->docs, (HWND)arg, HIWORD(key))) { return 0; }
            break;
        case WM_NOTIFY:
            if (s->docs && occ_docs_notify(s->docs, (const NMHDR*)arg)) { return 0; }
            break;
        case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC:
            if ((HWND)arg == s->address) {
                HBRUSH brush = s->dark ? s->address_dark : s->address_light;
                if (brush) {
                    occ_palette colors = occ_colors(s->dark);
                    SetTextColor((HDC)key, colors.text);
                    SetBkColor((HDC)key, colors.surface);
                    return (LRESULT)brush;
                }
            }
            if (s->docs) {
                LRESULT brush = occ_docs_control_color(s->docs, (HDC)key, (HWND)arg);
                if (brush) { return brush; }
            }
            break;
        case OCC_NAVIGATE:
            occ_activate(s, (occ_region){{0}, OCC_ACTION_NAVIGATE, 0});
            return 0;
        case OCC_SYNC_DONE:
            occ_sync_complete(s);
            return 0;
        case WM_TIMER:
            if (key == 1) {
                occ_sync(s, NULL, NULL);
                if (s->docs) { occ_docs_record_attendance(s->docs); }
            }
            if (key == 3) { occ_reminders_tick(s); }
            if (key == 4) { occ_editor_tick(s); occ_mail_poll(s->mail, window); }
            if (key == 5) { occ_engage_update(s); }
            if (key == 2 && s->smoke) {
                RECT bounds;
                KillTimer(window, 2);
                s->capture_failed = !GetClientRect(window, &bounds) ||
                    !occ_capture_bmp(s, s->smoke_path, bounds.right, bounds.bottom);
                DestroyWindow(window);
            }
            return 0;
        case WM_CLOSE:
            if (s->docs && !occ_docs_save_pending(s->docs)) { return 0; }
            if (s->docs) { occ_docs_record_attendance(s->docs); }
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            occ_workspace_release(s);
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcW(window, message, key, arg);
}
