/*
 ** browser_tabs_win32.c - 5 functions.
 ** occ_browser_changed - Adopt a controller's current visible state.
 ** occ_browser_popup - Apply the preview's popup policy.
 ** occ_browser_open - Open a controller in the shared browser profile.
 ** occ_browser_visibility - Hide inactive controllers and size the active one.
 ** occ_browser_shutdown - Release the workspace's browser tabs.
 ** See also: desktop_win32.h, browser_actions_win32.c, browser_win32.h.
 */
#include <stdlib.h>
#include <wchar.h>
#include "desktop_win32.h"
#include "capture_live_win32.h"

#ifdef OCC_WITH_BROWSER
static void occ_browser_changed(void* context, const occupation_browser_status* status) {
    occ_browser_tab* tab = context;
    occ_desktop* s = tab->owner;
    tab->back = status->can_go_back;
    tab->forward = status->can_go_forward;
    if (status->title) {
        wcsncpy(tab->title, status->title, 191);
        tab->title[191] = L'\0';
    }
    if (status->address) {
        wcsncpy(tab->address, wcscmp(status->address, L"about:blank") ? status->address : L"", 2048);
        tab->address[2048] = L'\0';
    }

    if (s->tab_count && tab == s->tabs[s->active_tab]) {
        occ_browser_visibility(s);
        if (status->state == OCCUPATION_BROWSER_FAILED) {
            swprintf(s->browser_notice, 160, L"WebView2 could not start (0x%08lx).", (unsigned long)status->error);
        }
    }

    InvalidateRect(s->window, NULL, FALSE);
}

static void occ_browser_popup(void* context, const occupation_browser_popup* popup) {
    occ_browser_tab* tab = context;
    occ_desktop* s = tab->owner;
    bool http = popup->address && (!_wcsnicmp(popup->address, L"https://", 8) ||
        !_wcsnicmp(popup->address, L"http://", 7));
    bool sized = popup->width > 0 && popup->height > 0;
    if (http && popup->user_initiated && s->view == OCC_BROWSER && s->tabs[s->active_tab] == tab &&
        (!sized || occ_browser_popup_policy(s, false) == 1) &&
        occ_browser_open(s, popup->address, OCC_BROWSER)) {
        occ_browser_tab* popup_tab = s->tabs[s->active_tab];
        popup_tab->opener = tab;
        popup_tab->popup_width = sized && popup->width <= 16384 ? (i32)popup->width : 0;
        popup_tab->popup_height = sized && popup->height <= 16384 ? (i32)popup->height : 0;
        occ_browser_visibility(s);
    } else {
        wcscpy(s->browser_notice, L"Blocked a popup.");
    }

    InvalidateRect(s->window, NULL, FALSE);
}
#endif

bool occ_browser_open(occ_desktop* s, const wchar_t* address, occ_view origin) {
    if (s->tab_count == OCC_TAB_LIMIT) {
        return false;
    }

    occ_browser_tab* tab = calloc(1, sizeof(*tab));
    if (!tab) { return false; }
    tab->owner = s;
    tab->origin = origin;
    if (address) { wcsncpy(tab->address, address, 2048); }
    s->tabs[s->tab_count++] = tab;
    s->active_tab = s->tab_count - 1;
#ifdef OCC_WITH_BROWSER
    if (!s->fixture) {
        HRESULT error;
        occupation_browser_config config = {s->window, s->profile, tab->address, tab,
            occ_browser_changed, occ_browser_popup};
        tab->browser = occupation_browser_create(&config, &error);
        if (!tab->browser) {
            swprintf(s->browser_notice, 160, L"WebView2 could not start (0x%08lx).", (unsigned long)error);
        }
    }
#endif

    occ_browser_visibility(s);
    return true;
}

void occ_browser_visibility(occ_desktop* s) {
    if (!s->window) { return; }

    RECT client;
    if (!GetClientRect(s->window, &client)) { return; }
    const i32 sizes[] = {28, 32, 38};
    i32 height = sizes[s->control];
    bool visible = s->view == OCC_BROWSER;
    if (s->address) {
        i32 inset = (height - 20) / 2;
        MoveWindow(s->address, 189, height + 26 + inset, client.right > 305 ? client.right - 297 : 8, 20, TRUE);
        if (visible && s->tab_count && GetFocus() != s->address) {
            SetWindowTextW(s->address, s->tabs[s->active_tab]->address);
        }
        ShowWindow(s->address, visible ? SW_SHOW : SW_HIDE);
    }
#ifdef OCC_WITH_BROWSER
    for (size_t i = 0; i < s->tab_count; ++i) {
        occ_browser_tab* tab = s->tabs[i];
        RECT bounds = occ_browser_bounds(s, tab);
        occupation_browser_layout(tab->browser, bounds, visible && i == s->active_tab && tab->address[0]);
    }
#endif
}

void occ_browser_shutdown(occ_desktop* s) {
    for (size_t i = 0; i < s->tab_count; ++i) {
#ifdef OCC_WITH_BROWSER
        occ_capture_closed(s, s->tabs[i]->browser);
        occupation_browser_destroy(s->tabs[i]->browser);
#endif
        free(s->tabs[i]);
    }

    s->tab_count = 0;
}
