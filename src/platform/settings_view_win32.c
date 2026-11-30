/*
 ** settings_view_win32.c - 3 functions.
 ** occ_setting_group - Begin a workspace settings card.
 ** occ_setting_sizes - Offer the three display sizes.
 ** occ_draw_settings - Render profile and configuration.
 ** See also: workspace_win32.h, workspace_win32.c.
 */
#include <wchar.h>
#include "workspace_win32.h"

static void occ_setting_group(occ_canvas* c, i32 right, i32 top, i32 bottom, const wchar_t* label) {
    occ_palette p = c->colors;
    occ_panel(c, OCC_RECT(33, top, right, bottom), p.panel, p.border, 10);
    occ_text(c, OCC_RECT(48, top + 13, right - 16, top + 34), label,
        p.ink[OCC_SETTINGS], c->body_size, FW_SEMIBOLD, DT_LEFT);
}

static void occ_setting_sizes(occ_canvas* c, i32 top, size_t selected, u32 action) {
    const wchar_t* choices[] = {L"Small", L"Medium", L"Large"};
    for (size_t i = 0; i < 3; ++i) {
        i32 x = 48 + (i32)i * 92;
        occ_button(c, OCC_RECT(x, top, x + 84, top + c->control_height), choices[i],
            action, i, true, selected == i);
    }
}

void occ_draw_settings(occ_canvas* c, const occupation_profile* profile, size_t control, size_t font,
    i32 popup, bool browser_open, const wchar_t* browser_notice) {
    i32 right = c->width - 33 < 593 ? c->width - 33 : 593;
    i32 step = c->control_height - 32;
    occ_palette p = c->colors;
    occ_text(c, OCC_RECT(33, 66 + step, right, 103 + step), L"Settings",
        p.ink[OCC_SETTINGS], c->body_size + 12, FW_SEMIBOLD, DT_LEFT);
    occ_setting_group(c, right, 112 + step, 398 + step, L"Workspace profile");
    wchar_t username[120] = L"Workspace profile unavailable";
    wchar_t display[520] = {0}, email[270] = {0};
    if (profile) {
        wchar_t member[64];
        occ_wide(member, 64, profile->username);
        swprintf(username, 120, L"Username · %ls", member);
        occ_wide(display, 520, profile->display_name);
        occ_wide(email, 270, profile->email);
    }

    occ_text(c, OCC_RECT(48, 157 + step, right, 183 + step), username, p.muted, c->body_size, FW_NORMAL, DT_LEFT);
    const wchar_t* labels[] = {L"Display name", L"Email shown in the Calls directory"};
    const wchar_t* values[] = {display, email};
    for (i32 i = 0; i < 2; ++i) {
        i32 y = 191 + 64 * i + step;
        occ_text(c, OCC_RECT(48, y, right, y + 21), labels[i],
            p.ink[OCC_SETTINGS], c->body_size, FW_NORMAL, DT_LEFT);
        occ_panel(c, OCC_RECT(48, y + 22, right - 15, y + 54), p.surface, p.border, 8);
        occ_text(c, OCC_RECT(57, y + 22, right - 23, y + 54), values[i],
            p.text, c->body_size, FW_NORMAL, DT_LEFT);
    }

    occ_button(c, OCC_RECT(48, 316 + step, 150, 348 + step),
        c->fixture ? L"Save profile" : L"Edit profile", OCC_ACTION_PROFILE, 0, c->online && profile, false);
    if (profile && profile->approved && profile->administrator) {
        occ_button(c, OCC_RECT(158, 316 + step, 290, 348 + step), L"Users & Devices",
            OCC_ACTION_ADMIN, 0, c->online, false);
    }
    occ_text(c, OCC_RECT(48, 359 + step, right, 385 + step), c->online ? L"Online" : L"Offline",
        p.muted, c->body_size, FW_NORMAL, DT_LEFT);

    occ_setting_group(c, right, 410 + step, 495 + 2 * step, L"Buttons and fields");
    occ_setting_sizes(c, 449 + step, control, OCC_ACTION_SIZE);
    occ_setting_group(c, right, 506 + 2 * step, 591 + 3 * step, L"Text");
    occ_setting_sizes(c, 546 + 2 * step, font, OCC_ACTION_FONT);

    occ_setting_group(c, right, 603 + 3 * step, 725 + 3 * step, L"Browser");
    occ_button(c, OCC_RECT(48, 643 + 3 * step, 235, 675 + 3 * step),
        popup == 1 ? L"Block popups for this site" : L"Allow popups for this site",
        OCC_ACTION_POPUP_SETTING, 0, popup >= 0, false);
    occ_button(c, OCC_RECT(243, 643 + 3 * step, 463, 675 + 3 * step), L"Clear saved website passwords",
        OCC_ACTION_CLEAR_PASSWORDS, 0, browser_open && !c->fixture, false);
    occ_text(c, OCC_RECT(48, 678 + 3 * step, right - 10, 707 + 3 * step), browser_notice,
        p.muted, c->body_size, FW_NORMAL, DT_LEFT);
    occ_setting_group(c, right, 736 + 3 * step, 786 + 3 * step, L"Company Engage channels");
    occ_setting_group(c, right, 797 + 3 * step, 918 + 3 * step, L"Updates");
    occ_button(c, OCC_RECT(48, 836 + 3 * step, 190, 868 + 3 * step), L"Check for updates",
        OCC_ACTION_UPDATE, 0, true, false);
    occ_button(c, OCC_RECT(198, 836 + 3 * step, 312, 868 + 3 * step), L"Install update", 0, 0, false, false);
    occ_text(c, OCC_RECT(48, 880 + 3 * step, right, 906 + 3 * step),
        c->fixture ? L"Installed version 1.0.0" : L"Native preview", p.muted, c->body_size, FW_NORMAL, DT_LEFT);
}
