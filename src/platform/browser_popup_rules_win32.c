/*
 ** browser_popup_rules_win32.c - 1 function.
 ** occ_browser_popup_policy - Read or toggle the current origin's popup preference.
 ** See also: browser_tabs_win32.c, settings_view_win32.c.
 */
#include "desktop_win32.h"
#include <wchar.h>
#include <winhttp.h>

i32 occ_browser_popup_policy(const occ_desktop* s, bool toggle) {
    if (s->fixture || !s->tab_count || s->active_tab >= s->tab_count) { return -1; }
    wchar_t host[256], path[MAX_PATH];
    URL_COMPONENTSW url = {.dwStructSize = sizeof(url), .lpszHostName = host, .dwHostNameLength = 256};
    if (!WinHttpCrackUrl(s->tabs[s->active_tab]->address, 0, 0, &url) ||
        !url.dwHostNameLength || url.dwHostNameLength >= 256 ||
        (url.nScheme != INTERNET_SCHEME_HTTP && url.nScheme != INTERNET_SCHEME_HTTPS)) {
        return -1;
    }

    for (size_t i = 0; i < url.dwHostNameLength; ++i) {
        wchar_t value = host[i];
        if (!((value >= L'a' && value <= L'z') || (value >= L'A' && value <= L'Z') ||
            (value >= L'0' && value <= L'9') || value == L'-' || value == L'.')) {
            return -1;
        }
    }

    if (swprintf(path, MAX_PATH, L"%ls\\workspace.ini", s->path) < 0) { return -1; }
    i32 allowed = GetPrivateProfileIntW(L"Browser popups", host, 0, path) == 1;
    if (toggle && WritePrivateProfileStringW(L"Browser popups", host, allowed ? L"0" : L"1", path)) {
        allowed = !allowed;
    }

    return allowed;
}
