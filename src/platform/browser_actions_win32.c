/*
 ** browser_actions_win32.c - 3 functions.
 ** occ_close_browser - Release one tab and restore its workspace origin.
 ** occ_password_clear_complete - Report the result of WebView2 profile clearing.
 ** occ_browser_action - Handle browser tab and address commands.
 ** See also: browser_tabs_win32.c, input_win32.c.
 */
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "desktop_win32.h"
#include "capture_live_win32.h"

static void occ_password_clear_complete(void* context, HRESULT status) {
    occ_desktop* s = context;
    wcscpy(s->browser_notice, SUCCEEDED(status) ? L"Saved website passwords were cleared."
        : L"Could not clear saved website passwords.");
    InvalidateRect(s->window, NULL, FALSE);
}

static void occ_close_browser(occ_desktop* s, size_t index) {
    if (index >= s->tab_count) { return; }
    occ_browser_tab* tab = s->tabs[index];
    occ_view origin = tab->origin;
    occ_browser_tab* opener = tab->opener;
    bool closed_active = index == s->active_tab;
#ifdef OCC_WITH_BROWSER
    occ_capture_closed(s, tab->browser);
    occupation_browser_destroy(tab->browser);
#endif
    for (size_t child = 0; child < s->tab_count; ++child) {
        if (s->tabs[child]->opener == tab) { s->tabs[child]->opener = opener; }
    }
    free(tab);
    memmove(s->tabs + index, s->tabs + index + 1, (s->tab_count - index - 1) * sizeof(*s->tabs));
    --s->tab_count;
    if (index < s->active_tab || (s->active_tab && s->active_tab == s->tab_count)) {
        --s->active_tab;
    }
    if (closed_active && opener) {
        for (size_t parent = 0; parent < s->tab_count; ++parent) {
            if (s->tabs[parent] == opener) { s->active_tab = parent; break; }
        }
    }

    if (closed_active && origin != OCC_BROWSER) {
        occ_activate(s, (occ_region){{0}, OCC_ACTION_PAGE, origin});
    } else if (!s->tab_count) {
        (void)occ_browser_open(s, NULL, OCC_BROWSER);
    }
}

void occ_browser_action(occ_desktop* s, occ_region action) {
    if (action.action == OCC_ACTION_BROWSER_ADD) {
        (void)occ_browser_open(s, NULL, OCC_BROWSER);
    } else if (action.action == OCC_ACTION_BROWSER_CLOSE) {
        occ_close_browser(s, action.item);
    } else if (action.action == OCC_ACTION_BROWSER_TAB && action.item < s->tab_count) {
        s->active_tab = action.item;
    } else if (s->tab_count && action.action == OCC_ACTION_CLEAR_PASSWORDS) {
        occupation_browser* browser = s->tabs[s->active_tab]->browser;
        if (browser && MessageBoxW(s->window, L"Clear saved website passwords from the browser profile?",
            L"Browser", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
            HRESULT result = occupation_browser_clear_passwords(browser, s, occ_password_clear_complete);
            if (FAILED(result)) { occ_password_clear_complete(s, result); }
        }
    } else if (s->tab_count && action.action == OCC_ACTION_NAVIGATE) {
        wchar_t address[2049] = {0};
        GetWindowTextW(s->address, address, 2049);
        if (!wcsstr(address, L"://") && wcscmp(address, L"about:blank") && address[0]) {
            wchar_t absolute[2049];
            if (swprintf(absolute, 2049, L"https://%ls", address) < 0) { return; }
            wcscpy(address, absolute);
        }
#ifdef OCC_WITH_BROWSER
        if (occupation_browser_navigate(s->tabs[s->active_tab]->browser, address)) {
            wcscpy(s->tabs[s->active_tab]->address, address);
            s->browser_notice[0] = L'\0';
        } else {
            wcscpy(s->browser_notice, L"Enter a valid HTTP or HTTPS address.");
        }
#endif
    } else if (s->tab_count) {
#ifdef OCC_WITH_BROWSER
        occupation_browser* browser = s->tabs[s->active_tab]->browser;
        if (action.action == OCC_ACTION_BROWSER_BACK) {
            (void)occupation_browser_back(browser);
        } else if (action.action == OCC_ACTION_BROWSER_FORWARD) {
            (void)occupation_browser_forward(browser);
        }
#endif
    }

    occ_browser_visibility(s);
}
