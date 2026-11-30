/*
 ** docs_timesheet_view_win32.c - 4 functions.
 ** paint_fixture_preview - Render a synthetic document for screenshot comparison.
 ** paint_attendance - Show the first, resumed, and last activity times.
 ** occ_docs_draw_timesheet - Paint attendance, optional history, and daily notes.
 ** occ_docs_fixture_page - Select Journal or Timesheet in the synthetic workspace.
 ** See also: docs_internal_win32.h, docs_timesheet_win32.c.
 */
#include "docs_internal_win32.h"
#include <wchar.h>

static void paint_fixture_preview(occ_canvas* c, i32 top, i32 right) {
    i32 edge = right < 1325 ? right : 1325;
    if (edge < 800) {
        return;
    }

    COLORREF ink = OCC_RGB(50, 85, 87);
    occ_panel(c, OCC_RECT(605, top, edge, top + 360), OCC_RGB(245, 245, 245), CLR_INVALID, 0);
    occ_panel(c, OCC_RECT(690, top + 30, edge - 85, top + 330),
              OCC_RGB(255, 255, 255), OCC_RGB(217, 217, 217), 8);
    occ_text(c, OCC_RECT(720, top + 59, edge - 95, top + 102), L"Planning document", ink, 26, FW_NORMAL, DT_LEFT);
    occ_text(c, OCC_RECT(720, top + 113, edge - 95, top + 144), L"Outline and action items", ink, 18, FW_NORMAL, DT_LEFT);
    occ_text(c, OCC_RECT(720, top + 155, edge - 95, top + 183), L"• Review the sprint handoff", ink, 16, FW_NORMAL, DT_LEFT);
    occ_text(c, OCC_RECT(720, top + 189, edge - 95, top + 217), L"• Record outstanding decisions", ink, 16, FW_NORMAL, DT_LEFT);
    occ_text(c, OCC_RECT(720, top + 263, edge - 95, top + 290), L"Sample workspace", ink, 14, FW_NORMAL, DT_LEFT);
}

static i32 paint_attendance(occ_docs* docs, occ_canvas* c, i32 right) {
    i32 top = docs->page_date.bottom + 10;
    occ_text(c, OCC_RECT(325, top - 1, right, top + 24), docs->first, c->colors.muted, c->body_size, FW_NORMAL, DT_LEFT);
    top += 25;
    if (*docs->resume) {
        occ_text(c, OCC_RECT(325, top - 2, right, top + 23), docs->resume, c->colors.muted, c->body_size, FW_NORMAL, DT_LEFT);
        top += 25;
    }

    occ_text(c, OCC_RECT(325, top - 1, right, top + 23), docs->last, c->colors.muted, c->body_size, FW_NORMAL, DT_LEFT);
    top += 29;
    if (docs->fixture) {
        occ_panel(c, OCC_RECT(326, top + 7, 340, top + 21), c->colors.surface, c->colors.muted, 0);
        occ_text(c, OCC_RECT(344, top - 1, right, top + 27), L"Capture the primary desktop every 20 minutes while active",
                 c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);
        occ_text(c, OCC_RECT(327, top + 29, right, top + 57),
                 L"Desktop captures can include other apps. Images and descriptions stay on this device.",
                 c->colors.muted, c->body_size, FW_NORMAL, DT_LEFT);
        top += 64;
    }

    return top;
}

void occ_docs_draw_timesheet(occ_docs* docs, occ_canvas* c) {
    i32 right = c->width - 33, line = paint_attendance(docs, c, right);
    i32 notes_top = c->height - 241;
    i32 snapshot_bottom = docs->notes ? notes_top - 40 : c->height - 106;
    i32 list_top = line + 29;
    occ_rect list = OCC_RECT(325, list_top, 593, snapshot_bottom);
    occ_text(c, OCC_RECT(326, line - 1, 590, line + 24), L"Hourly snapshots",
             c->colors.ink[OCC_DOCS], c->body_size, FW_SEMIBOLD, DT_LEFT);
    occ_panel(c, list, c->colors.surface, c->colors.border, 10);
    if (docs->fixture && docs->has_snapshot) {
        occ_text(c, OCC_RECT(338, list_top + 12, 581, list_top + 39), L"09:00  +05:30",
                 c->colors.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
        occ_panel(c, OCC_RECT(337, list_top + 35, 586, list_top + 67), c->colors.panel, c->colors.border, 6);
        occ_text(c, OCC_RECT(346, list_top + 35, 581, list_top + 67), L"9:00 AM",
                 c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);
        occ_text(c, OCC_RECT(338, list_top + 71, 581, list_top + 99), L"10:00  +05:30",
                 c->colors.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
        occ_text(c, OCC_RECT(346, list_top + 99, 581, list_top + 128), L"10:00 AM",
                 c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);
        if (docs->snapshot) {
            i32 preview_right = right < 1325 ? right : 1325;
            occ_docs_snapshot_preview(docs, c, OCC_RECT(605, list_top, preview_right, list_top + 360));
        } else if (!docs->frame_count) {
            paint_fixture_preview(c, list_top, right);
        }
    } else {
        occ_docs_snapshot_draw(docs, c, list, right, line);
    }
    if (*docs->snapshot_description) {
        wchar_t description[560];
        swprintf(description, 560, L"Local model description · %ls", docs->snapshot_description);
        occ_text(c, OCC_RECT(605, line - 1, right, line + 24), description, c->colors.muted,
                 c->body_size, FW_NORMAL, DT_LEFT);
    }

    i32 notes_y = docs->notes ? notes_top : c->height - 68;
    docs->notes_toggle = OCC_RECT(325, notes_y - 30, 500, notes_y - 1);
    occ_text(c, docs->notes_toggle, docs->notes ? L"⌃  Daily notes" : L"⌄  Daily notes",
             c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);
    occ_rect editor = {0};
    if (docs->notes) {
        editor = OCC_RECT(325, notes_top, right, c->height - 106);
        occ_panel(c, editor, docs->empty ? c->colors.panel : c->colors.surface, c->colors.border, 8);
        if (!c->dark && !docs->empty && editor.bottom > editor.top + 18) {
            // Split the thin note field edge over its two surrounding rows.
            const COLORREF light_edge[] = {
                OCC_RGB(229, 231, 235), OCC_RGB(249, 249, 250),
                OCC_RGB(239, 240, 243), OCC_RGB(239, 240, 243)
            };
            const i32 rows[] = {editor.top, editor.top + 1, editor.bottom - 2, editor.bottom - 1};
            for (size_t edge = 0; edge < sizeof(rows) / sizeof(*rows); ++edge) {
                occ_panel(c, OCC_RECT(editor.left + 8, rows[edge], editor.right - 8, rows[edge] + 1),
                          light_edge[edge], CLR_INVALID, 0);
            }
        }

        if (docs->fixture) {
            wchar_t notes[120] = {0};
            GetWindowTextW(docs->editor, notes, 120);
            occ_text(c, OCC_RECT(editor.left + 10, editor.top + 1, editor.right - 9, editor.top + 22),
                     notes, c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);
        }
    }

    occ_docs_edit_layout(docs, c, editor);
    docs->save = OCC_RECT(325, c->height - 39 - c->control_height, 419, c->height - 39);
    if (docs->notes) {
        occ_text(c, OCC_RECT(325, editor.bottom + 4, right, docs->save.top), docs->status,
                 c->colors.muted, c->body_size, FW_NORMAL, DT_LEFT);
        occ_button(c, docs->save, L"Save page", OCC_ACTION_DOCS, 0, docs->dirty, false);
    }
}

void occ_docs_fixture_page(occ_docs* docs, bool timesheet) {
    if (!docs || !docs->fixture) {
        return;
    }

    if (timesheet) {
        docs->page_day = (SYSTEMTIME){.wYear = 2026, .wMonth = 11, .wDay = 20};
    }

    (void)occ_docs_open_page(docs, timesheet ? OCC_DOC_TIMESHEET : OCC_DOC_JOURNAL);
}
