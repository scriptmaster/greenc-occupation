/*
 ** mail_account_view_win32.c - 3 functions.
 ** occ_mail_input_border - Draw a fractional-pixel hairline on a rounded field.
 ** occ_mail_account_fields - Paint editable draft fields and protocol.
 ** occ_mail_draw_accounts - Paint the account editor.
 ** See also: mail_view_win32.c, mail_account_actions_win32.c.
 */
#include "mail_private_win32.h"

#include <wchar.h>

static void occ_mail_input_border(occ_canvas* c, occ_rect area, size_t index) {
    // This form's text inputs fall between physical scan lines in its inherited layout.
    // Split each one-pixel stroke across its two neighboring rows, leaving rounded ends intact.
    static const u8 coverage[][4] = {
        {190, 18, 141, 67}, {30, 196, 6, 226}, {128, 67, 67, 128}, {0, 0, 0, 0},
        {67, 141, 18, 190}, {159, 36, 97, 97}, {255, 0, 255, 0}, {97, 97, 36, 159}
    };
    if (c->dark || c->control_height != 32 || c->height < 820) { return; }

    const i32 rows[] = {area.top, area.top + 1, area.bottom - 1, area.bottom};
    COLORREF surface = c->colors.surface, border = c->colors.border;
    for (size_t i = 0; i < _countof(rows); ++i) {
        u32 alpha = coverage[index][i];
        COLORREF shade = OCC_RGB(
            (alpha * GetRValue(border) + (255 - alpha) * GetRValue(surface) + 127) / 255,
            (alpha * GetGValue(border) + (255 - alpha) * GetGValue(surface) + 127) / 255,
            (alpha * GetBValue(border) + (255 - alpha) * GetBValue(surface) + 127) / 255);
        occ_panel(c, OCC_RECT(area.left + 9, rows[i], area.right - 9, rows[i] + 1), shade, shade, 0);
    }
}

static void occ_mail_account_fields(occ_canvas* c, const occ_mail* mail,
    i32 left, i32 right, i32 top, i32 spacing) {
    occ_palette p = c->colors;
    wchar_t inport[8], outport[8], secret[17];
    swprintf(inport, _countof(inport), L"%u", mail->draft.incoming_port);
    swprintf(outport, _countof(outport), L"%u", mail->draft.outgoing_port);
    size_t length = wcslen(mail->draft.password);
    if (length > 16) { length = 16; }
    wmemset(secret, L'•', length);
    secret[length] = 0;

    const wchar_t* labels[] = {
        L"From email address", L"Username", L"Password or app password", L"Incoming protocol",
        L"Incoming TLS hostname", L"Incoming TLS port", L"Outgoing SMTP hostname", L"Outgoing SMTP port"
    };
    const wchar_t* values[] = {
        mail->draft.sender, mail->draft.username, secret, mail->draft.pop3 ? L"POP3" : L"IMAP",
        mail->draft.incoming, inport, mail->draft.outgoing, outport
    };
    for (size_t index = 0; index < _countof(labels); ++index) {
        i32 y = top + (i32)index * spacing / 3;
        i32 label_height = c->height < 820 ? 19 : 23;
        occ_rect field = OCC_RECT(left, y + label_height, right, y + label_height + c->control_height);
        occ_text(c, OCC_RECT(left, y, right, y + label_height), labels[index], p.text,
            c->body_size, FW_SEMIBOLD, DT_LEFT);
        if (index == 3) {
            occ_mail_selector(c, field, values[index], mail->transfer ? 0 : OCC_MAIL_FIELD, index);
            continue;
        }

        occ_panel(c, field, p.surface, p.border, 8);
        occ_mail_input_border(c, field, index);
        occ_text(c, OCC_RECT(left + 9, field.top, right - 8, field.bottom), values[index],
            p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
        if (!mail->transfer) { occ_hit(c, field, OCC_MAIL_FIELD, index); }
    }
}

void occ_mail_draw_accounts(occ_canvas* c, const occ_mail* mail, i32 top) {
    occ_palette p = c->colors;
    i32 width = c->width - 124;
    if (width > 560) { width = 560; }
    if (width < 80) { return; }

    i32 left = (c->width - 17 - width) / 2;
    i32 right = left + width;
    i32 spacing = (c->control_height + 24) * 3 + 2;
    if (c->height < 820) { spacing -= 12; }
    occ_mail_account_fields(c, mail, left, right, top, spacing);

    i32 y = top + 7 * spacing / 3 + (c->height < 820 ? 20 : 24) + c->control_height + 4;
    occ_rect tls = OCC_RECT(left + 2, y + 4, left + 14, y + 17);
    occ_panel(c, tls, p.surface, p.muted, 0);
    if (mail->draft.starttls) {
        occ_text(c, tls, L"✓", p.focus, c->body_size - 1, FW_SEMIBOLD, DT_CENTER);
    }

    occ_text(c, OCC_RECT(left + 20, y, right, y + 23), L"Use SMTP STARTTLS", p.text,
        c->body_size, FW_SEMIBOLD, DT_LEFT);
    if (!mail->transfer) { occ_hit(c, OCC_RECT(left, y, right, y + 23), OCC_MAIL_TLS, 0); }
    occ_button(c, OCC_RECT(left, y + 27, left + 114, y + 27 + c->control_height), L"Save account",
        OCC_MAIL_SAVE, 0, !mail->transfer, false);
    occ_button(c, OCC_RECT(left + 122, y + 27, left + 257, y + 27 + c->control_height), L"Remove account",
        OCC_MAIL_REMOVE, 0, !mail->transfer && (mail->editing < mail->store.count || mail->fixture), false);

    if (c->height > 400) {
        COLORREF rail = c->dark ? p.panel : OCC_RGB(240, 240, 240);
        COLORREF arrow = c->dark ? p.muted : OCC_RGB(206, 206, 206);
        occ_panel(c, OCC_RECT(c->width - 76, top - 1, c->width - 59, c->height - 94), rail, rail, 0);
        occ_text(c, OCC_RECT(c->width - 76, top, c->width - 59, top + 16), L"⌃", arrow, 11, FW_NORMAL, DT_CENTER);
        occ_text(c, OCC_RECT(c->width - 76, c->height - 110, c->width - 59, c->height - 94), L"⌄", arrow,
            11, FW_NORMAL, DT_CENTER);
    }
}
