/*
 ** mail_messages_view_win32.c - 3 functions.
 ** occ_mail_draw_draft - Paint the sender's current draft and submit action.
 ** occ_mail_draw_inbox - Paint the current inbox listing.
 ** occ_mail_draw_messages - Select the Inbox or Compose surface.
 ** See also: mail_view_win32.c, mail_transfer_win32.c.
 */
#include "mail_private_win32.h"

#include <wchar.h>

static void occ_mail_draw_draft(occ_canvas* c, const occ_mail* mail, i32 top) {
    occ_palette p = c->colors;
    const wchar_t* labels[] = {L"To", L"Subject", L"Message"};
    const wchar_t* entries[] = {mail->recipient, mail->subject, mail->body};
    i32 right = c->width > 90 ? c->width - 62 : 90;
    i32 y = top;
    for (size_t i = 0; i < _countof(labels); ++i) {
        i32 height = i == 2 ? 5 * c->control_height : c->control_height;
        occ_text(c, OCC_RECT(62, y, right, y + 23), labels[i], p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
        occ_rect bounds = OCC_RECT(62, y + 23, right, y + 23 + height);
        occ_panel(c, bounds, p.surface, p.border, 8);
        occ_text(c, OCC_RECT(71, bounds.top, right - 9, bounds.top + c->control_height), entries[i],
            p.text, c->body_size, FW_NORMAL, DT_LEFT);
        if (!mail->transfer) { occ_hit(c, bounds, OCC_MAIL_COMPOSE_FIELD, i); }
        y = bounds.bottom + 8;
    }

    occ_button(c, OCC_RECT(62, y + 2, 155, y + c->control_height + 2), L"Send",
        OCC_MAIL_SEND, 0, mail->store.count && !mail->transfer, false);
}

static void occ_mail_draw_inbox(occ_canvas* c, const occ_mail* mail, i32 top) {
    occ_palette p = c->colors;
    occ_button(c, OCC_RECT(62, top, 150, top + c->control_height), L"Refresh", OCC_MAIL_REFRESH,
        0, mail->store.count && !mail->transfer, false);
    i32 y = top + c->control_height + 14;
    for (size_t index = mail->count; index > 0 && y < c->height - 122; --index) {
        wchar_t label[84];
        swprintf(label, _countof(label), L"Message %u", mail->messages[index - 1]);
        occ_rect bounds = OCC_RECT(62, y, c->width - 62, y + c->control_height);
        occ_panel(c, bounds, p.surface, p.border, 8);
        occ_text(c, OCC_RECT(72, y, c->width - 65, bounds.bottom), label, p.text,
            c->body_size, FW_NORMAL, DT_LEFT);
        if (!mail->transfer) { occ_hit(c, bounds, OCC_MAIL_OPEN_RESULT, index - 1); }
        y += c->control_height + 6;
    }
}

void occ_mail_draw_messages(occ_canvas* c, const occ_mail* mail, i32 top) {
    if (mail->page == OCC_MAIL_COMPOSE) {
        occ_mail_draw_draft(c, mail, top);
    } else {
        occ_mail_draw_inbox(c, mail, top);
    }
}
