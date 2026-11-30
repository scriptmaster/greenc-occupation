/*
 ** reminders_view_win32.c - 5 functions.
 ** occ_row_coverage - Measure how much of one pixel a row covers.
 ** occ_row_channel - Composite the card stroke and fill over the canvas.
 ** occ_reminder_card - Paint the fractional vertical extent of a reminder row.
 ** occ_reminder_field - Paint one field and associate it with its rule editor.
 ** occ_reminders_draw - Draw a scrollable reminder list.
 ** See also: reminders_win32.h, reminders_input_win32.c.
 */
#include <wchar.h>
#include "reminders_win32.h"

static i32 occ_row_coverage(i32 y, i32 from, i32 to) {
    i32 pixel = y * 8;
    i32 first = pixel > from ? pixel : from;
    i32 last = pixel + 8 < to ? pixel + 8 : to;
    return last > first ? last - first : 0;
}

static i32 occ_row_channel(i32 surface, i32 border, i32 panel, i32 stroke, i32 fill) {
    /* Round premultiplied source and retained destination separately, as in the reference compositor. */
    i32 edge_alpha = stroke * 32;
    i32 fill_alpha = fill * 32;
    i32 under = (border * edge_alpha + 128) / 256 + (surface * (256 - edge_alpha) + 112) / 256;
    return (panel * fill_alpha + 128) / 256 + (under * (256 - fill_alpha) + 112) / 256;
}

static void occ_reminder_card(occ_canvas* c, i32 top, i32 bottom) {
    occ_palette p = c->colors;
    i32 start = top / 8;
    i32 finish = (bottom + 7) / 8;
    occ_panel(c, OCC_RECT(46, start, c->width - 46, finish), p.panel, p.border, 8);
    /* Preserve the subpixel border coverage across the row's straight edges. */
    const i32 edges[] = {start, start + 1, finish - 2, finish - 1};
    for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i) {
        i32 y = edges[i];
        i32 fill = occ_row_coverage(y, top + 8, bottom - 8);
        i32 stroke = occ_row_coverage(y, top, bottom) - fill;
        COLORREF row = RGB(
            occ_row_channel(GetRValue(p.surface), GetRValue(p.border), GetRValue(p.panel), stroke, fill),
            occ_row_channel(GetGValue(p.surface), GetGValue(p.border), GetGValue(p.panel), stroke, fill),
            occ_row_channel(GetBValue(p.surface), GetBValue(p.border), GetBValue(p.panel), stroke, fill));
        occ_panel(c, OCC_RECT(54, y, c->width - 54, y + 1), row, CLR_INVALID, 0);
    }
}

static void occ_reminder_field(occ_canvas* c, i32 x, i32 right, i32 y,
    const wchar_t* label, const wchar_t* text, size_t index) {
    occ_palette p = c->colors;
    occ_text(c, OCC_RECT(x, y, right + 18, y + 22), label, p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
    occ_rect field = OCC_RECT(x, y + 23, right, y + 55);
    occ_panel(c, field, p.surface, p.border, 8);
    occ_text(c, OCC_RECT(x + 9, y + 23, right - 8, y + 55), text, p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
    occ_hit(c, field, OCC_REMINDER_EDIT, index);
}

void occ_reminders_draw(occ_canvas* c, const occ_reminders* reminders, size_t offset) {
    if (!reminders) { return; }
    occ_palette p = c->colors;
    i32 y = 158;
    for (size_t i = offset; i < reminders->count && y + 174 < c->height; ++i) {
        const occ_reminder* rule = &reminders->rows[i];
        i32 position = 1269 + (i32)(i - offset) * 1029;
        y = position / 8;
        occ_reminder_card(c, position, position + 965);
        wchar_t minutes[16];
        swprintf(minutes, 16, L"%u", rule->minutes);
        occ_reminder_field(c, 57, 252, y + 11, L"Reminder", rule->title, i);
        occ_reminder_field(c, 273, 396, y + 11, L"Minutes between alerts", minutes, i);
        occ_reminder_field(c, 417, 657, y + 11, L"Destination (optional)", rule->target, i);
        occ_panel(c, OCC_RECT(58, y + 85, 72, y + 98), p.surface, p.muted, 0);
        if (rule->enabled) {
            occ_text(c, OCC_RECT(57, y + 84, 72, y + 99), L"✓", p.focus, c->body_size, FW_NORMAL, DT_CENTER);
        }

        occ_text(c, OCC_RECT(76, y + 76, 127, y + 108), L"Enabled", p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
        occ_hit(c, OCC_RECT(54, y + 76, 128, y + 106), OCC_REMINDER_TOGGLE, i);
        occ_button(c, OCC_RECT(128, y + 72, 200, y + 104), L"Open", OCC_REMINDER_OPEN, i, rule->target[0] != 0, false);
        occ_button(c, OCC_RECT(208, y + 72, 289, y + 104), L"Remove", OCC_REMINDER_REMOVE, i, true, false);
        y = (position + 1029) / 8;
    }

    occ_button(c, OCC_RECT(46, y, 164, y + 32), L"Add reminder", OCC_REMINDER_ADD, 0,
        reminders->count < OCC_REMINDER_LIMIT, false);
    occ_button(c, OCC_RECT(172, y, 299, y + 32), L"Save reminders", OCC_REMINDER_SAVE, 0, true, false);
    occ_text(c, OCC_RECT(46, y + 35, c->width - 50, y + 61), reminders->status,
        p.muted, c->body_size, FW_NORMAL, DT_LEFT);
}
