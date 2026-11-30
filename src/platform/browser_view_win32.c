/*
 ** browser_view_win32.c - 3 functions.
 ** occ_browser_tabs - Draw the tab strip, address bar and status.
 ** occ_browser_subtitle - Display the address or new tab label.
 ** occ_browser_bounds - Measure the ordinary or compact tab content area.
 ** See also: desktop_win32.h, browser_tabs_win32.c.
 */
#include "desktop_win32.h"

RECT occ_browser_bounds(occ_desktop* s, const occ_browser_tab* tab) {
    RECT bounds = {0};
    if (!GetClientRect(s->window, &bounds)) { return bounds; }

    const i32 sizes[] = {28, 32, 38};
    bounds.top = sizes[s->control] * 2 + 32;
    bounds.bottom -= 26;
    if (tab->popup_width && tab->popup_width < bounds.right) {
        bounds.left = (bounds.right - tab->popup_width) / 2;
        bounds.right = bounds.left + tab->popup_width;
    }
    if (tab->popup_height && tab->popup_height < bounds.bottom - bounds.top) {
        bounds.top += (bounds.bottom - bounds.top - tab->popup_height) / 2;
        bounds.bottom = bounds.top + tab->popup_height;
    }

    return bounds;
}

static const wchar_t* occ_browser_subtitle(const occ_browser_tab* tab) {
    const wchar_t* address = tab->address;
    if (!*address || !lstrcmpW(address, L"about:blank")) {
        return L"New tab";
    }
    if (tab->title[0]) { return tab->title; }

    const wchar_t* scheme = wcsstr(address, L"://");
    return scheme ? scheme + 3 : address;
}

void occ_browser_tabs(occ_desktop* s, occ_canvas* c) {
    occ_palette p = c->colors;
    i32 bar = c->control_height + 17;
    i32 available = c->width - 300;
    i32 left = 367;
    for (size_t i = 0; i < s->tab_count && left < available - 60; ++i) {
        occ_browser_tab* tab = s->tabs[i];
        i32 width = wcslen(occ_browser_subtitle(tab)) > 12 ? 188 : 104;
        if (left + width > available - 26) { break; }
        occ_rect bounds = OCC_RECT(left, 16, left + width, bar + 1);
        occ_tab(c, bounds, L"", i == s->active_tab, p.text, p.panel, false);
        occ_text(c, OCC_RECT(left + 9, 16, left + width - 22, bar + 1),
            occ_browser_subtitle(tab), p.text, c->body_size, FW_NORMAL, DT_LEFT);
        occ_hit(c, bounds, OCC_ACTION_BROWSER_TAB, i);
        occ_rect close = OCC_RECT(left + width - 22, 20, left + width - 7, bar - 1);
        occ_text(c, close, L"×", p.text, c->body_size, FW_NORMAL, DT_CENTER);
        occ_hit(c, close, OCC_ACTION_BROWSER_CLOSE, i);
        left += width + 4;
    }

    if (left + 28 < available && s->tab_count < OCC_TAB_LIMIT) {
        occ_rect add = OCC_RECT(left, 18, left + 22, bar + 1);
        occ_text(c, add, L"+", p.text, c->body_size, FW_NORMAL, DT_CENTER);
        occ_hit(c, add, OCC_ACTION_BROWSER_ADD, 0);
    }

    i32 top = bar + 9;
    occ_browser_tab* selected = s->tab_count ? s->tabs[s->active_tab] : NULL;
    occ_button(c, OCC_RECT(12, top, 84, top + c->control_height), L"Back",
        OCC_ACTION_BROWSER_BACK, 0, c->fixture || (selected && selected->back), false);
    occ_button(c, OCC_RECT(92, top, 172, top + c->control_height), L"Forward",
        OCC_ACTION_BROWSER_FORWARD, 0, c->fixture || (selected && selected->forward), false);
    occ_panel(c, OCC_RECT(180, top, c->width - 100, top + c->control_height),
        p.surface, s->fixture ? p.focus : p.border, 8);
    if (s->fixture && selected) {
        occ_text(c, OCC_RECT(189, top, c->width - 106, top + c->control_height),
            s->dark ? L"https://example.test/workspace" : selected->address,
            p.text, c->body_size, FW_NORMAL, DT_LEFT);
    }

    occ_button(c, OCC_RECT(c->width - 92, top, c->width - 20, top + c->control_height), L"Go",
        OCC_ACTION_NAVIGATE, 0, true, false);
    if (s->browser_notice[0]) {
        occ_text(c, OCC_RECT(12, c->height - 26, c->width - 12, c->height), s->browser_notice,
            p.muted, c->body_size, FW_NORMAL, DT_LEFT);
    }
    if ((!selected || !selected->address[0]) && (!s->fixture || s->dark)) {
        i32 mid = (c->height + 96) / 2;
        occ_text(c, OCC_RECT(16, mid - 12, c->width - 16, mid + 12),
            L"Enter a web address to get started.", p.muted, c->body_size, FW_NORMAL, DT_CENTER);
    }
}
