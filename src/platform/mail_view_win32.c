/*
 ** mail_view_win32.c - 3 functions.
 ** occ_mail_selector - Paint a simulated native combo control.
 ** occ_mail_tabs - Paint the account toolbar and mailbox tabs.
 ** occ_mail_draw - Paint the active mail surface.
 ** See also: mail_account_view_win32.c, mail_messages_view_win32.c.
 */
#include "mail_private_win32.h"

void occ_mail_selector(occ_canvas* c, occ_rect area, const wchar_t* label, u32 action, size_t item) {
    for (i32 row = area.top + 1; row < area.bottom - 1; ++row) {
        i32 range = area.bottom - area.top - 3;
        u8 value = (u8)(240 - (11 * (row - area.top - 1) + 2 * range / 3) / range);
        COLORREF shade = c->dark ? c->colors.panel : OCC_RGB(value, value, value);
        occ_panel(c, OCC_RECT(area.left + 1, row, area.right - 1, row + 1), shade, shade, 0);
    }

    COLORREF edge = c->dark ? c->colors.border : OCC_RGB(172, 172, 172);
    occ_panel(c, OCC_RECT(area.left, area.top, area.right, area.top + 1), edge, edge, 0);
    occ_panel(c, OCC_RECT(area.left, area.bottom - 1, area.right, area.bottom), edge, edge, 0);
    occ_panel(c, OCC_RECT(area.left, area.top, area.left + 1, area.bottom), edge, edge, 0);
    occ_panel(c, OCC_RECT(area.right - 1, area.top, area.right, area.bottom), edge, edge, 0);
    occ_text(c, OCC_RECT(area.left + 7, area.top, area.right - 17, area.bottom), label,
        c->colors.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
    occ_text(c, OCC_RECT(area.right - 14, area.top, area.right - 3, area.bottom), L"⌄",
        c->colors.text, 11, FW_NORMAL, DT_CENTER);
    if (action) { occ_hit(c, area, action, item); }
}

static void occ_mail_tabs(occ_canvas* c, const occ_mail* mail, i32 top, i32 frame) {
    occ_palette p = c->colors;
    const wchar_t* selected = mail->store.count ? mail->store.accounts[mail->store.active].sender : L"";
    i32 right = c->width < 630 ? c->width - 365 : 266;
    if (right < 110) { right = 110; }

    occ_mail_selector(c, OCC_RECT(46, top, right, top + c->control_height), selected,
        mail->store.count && !mail->transfer ? OCC_MAIL_CHOOSE : 0, 0);
    occ_button(c, OCC_RECT(right + 8, top, right + 118, top + c->control_height), L"Add account",
        OCC_MAIL_ADD, 0, mail->store.count < OCC_MAIL_ACCOUNT_LIMIT && !mail->transfer, false);
    occ_button(c, OCC_RECT(right + 126, top, right + 232, top + c->control_height), L"Open Gmail",
        OCC_MAIL_GMAIL, 0, true, false);
    i32 bottom = c->height - 80;
    i32 right_edge = c->width - 46;
    COLORREF hairline = c->dark ? p.border : OCC_RGB(239, 240, 243);
    occ_panel(c, OCC_RECT(46, frame, right_edge, bottom), p.surface, hairline, 12);
    occ_panel(c, OCC_RECT(46, frame, 47, frame + 12), p.border, p.border, 0);
    occ_panel(c, OCC_RECT(47, frame - 1, right_edge - 12, frame + 1), hairline, hairline, 0);
    occ_panel(c, OCC_RECT(58, bottom - 2, right_edge - 12, bottom), hairline, hairline, 0);

    static const wchar_t* const names[] = {L"Inbox", L"Compose", L"Accounts"};
    for (size_t index = 0; index < _countof(names); ++index) {
        i32 x = 46 + (i32)index * 100;
        occ_rect area = OCC_RECT(x, frame - c->control_height - 1, x + 96, frame + 1);
        occ_tab(c, area, names[index], index == (size_t)mail->page, p.text, p.panel, true);
        occ_hit(c, area, OCC_MAIL_TAB, index);
    }
}

void occ_mail_draw(occ_canvas* c, occ_mail* mail) {
    if (!mail) { return; }
    occ_palette p = c->colors;
    i32 d = c->control_height - 32;
    occ_text(c, OCC_RECT(46, 112, c->width - 46, 149), L"Email", p.text,
        c->body_size + 12, FW_SEMIBOLD, DT_LEFT);
    occ_mail_tabs(c, mail, 159 + d, 230 + d * 2);
    if (mail->page == OCC_MAIL_ACCOUNTS) {
        occ_mail_draw_accounts(c, mail, 244 + d * 2);
    } else {
        occ_mail_draw_messages(c, mail, 244 + d * 2);
    }

    occ_text(c, OCC_RECT(46, c->height - 77, c->width - 46, c->height - 51), mail->status,
        p.muted, c->body_size, FW_SEMIBOLD, DT_LEFT);
}
