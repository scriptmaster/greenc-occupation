/*
 ** docs_view_win32.c - 5 functions.
 ** draw_date_field - Draw a compact date entry and calendar affordance.
 ** draw_index_row - Paint a section or selectable document row.
 ** draw_journal_days - Paint the visible calendar-date list.
 ** draw_index - Paint the collapsible personal and company index.
 ** occ_docs_draw - Paint the selected document page and position its editor.
 ** See also: occupation_docs.h, docs_input_win32.c, docs_timesheet_view_win32.c.
 */
#include "docs_internal_win32.h"
#include <string.h>
#include <wchar.h>

static void draw_date_field(occ_canvas* c, occ_rect area, const SYSTEMTIME* day) {
    wchar_t text[64] = {0};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, day, NULL, text, 64, NULL);
    occ_panel(c, area, c->colors.surface, c->colors.border, 8);
    occ_text(c, OCC_RECT(area.left + 15, area.top + 1, area.right - 31, area.bottom + 1),
             text, c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);

    i32 x = area.right - 24, y = (area.top + area.bottom) / 2 - 5;
    COLORREF ink = c->colors.muted;
    occ_panel(c, OCC_RECT(x, y + 1, x + 14, y + 13), c->colors.surface, ink, 0);
    occ_panel(c, OCC_RECT(x + 1, y + 5, x + 13, y + 6), ink, CLR_INVALID, 0);
    occ_panel(c, OCC_RECT(x + 4, y - 1, x + 5, y + 4), ink, CLR_INVALID, 0);
    occ_panel(c, OCC_RECT(x + 9, y - 1, x + 10, y + 4), ink, CLR_INVALID, 0);
}

static void draw_index_row(occ_canvas* c, occ_rect area, const wchar_t* label, bool selected,
                           const wchar_t* disclosure, i32 label_width) {
    if (selected) {
        occ_panel(c, OCC_RECT(area.left - 6, area.top, area.left + label_width, area.bottom),
                  c->colors.accent[OCC_DOCS], CLR_INVALID, 0);
    }
    if (disclosure) {
        occ_text(c, OCC_RECT(area.left - 20, area.top, area.left, area.bottom),
                 disclosure, c->colors.muted, 11, FW_NORMAL, DT_LEFT);
    }

    occ_text(c, area, label, selected ? c->colors.ink[OCC_DOCS] : c->colors.text,
             c->body_size, FW_NORMAL, DT_LEFT);
}

static i32 draw_journal_days(occ_docs* docs, occ_canvas* c, i32 top) {
    docs->day_area = OCC_RECT(103, top, 287, top + 232);
    occ_panel(c, docs->day_area, c->colors.surface, c->colors.border, 10);
    size_t selected = occ_docs_date_index(docs, docs->journal_day);
    for (size_t row = 0; row < 7 && row + docs->day_scroll < docs->day_count; ++row) {
        size_t index = row + docs->day_scroll;
        i32 y = top + 7 + (i32)row * 32;
        if (index == selected) {
            occ_panel(c, OCC_RECT(110, y, 264, y + 32), c->colors.panel, c->colors.border, 7);
        }

        wchar_t text[64] = {0};
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &docs->days[index], L"ddd, MMM d, yyyy", text, 64, NULL);
        occ_text(c, OCC_RECT(119, y + 1, 263, y + 33), text, c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);
    }

    i32 track_y = top + 8, track_size = 217;
    i32 thumb_size = docs->day_count > 7 ? 14 : track_size;
    size_t max_scroll = docs->day_count > 7 ? docs->day_count - 7 : 0;
    i32 thumb_y = track_y + (max_scroll ? (i32)(docs->day_scroll * (size_t)(track_size - thumb_size) / max_scroll) : 0);
    occ_panel(c, OCC_RECT(269, track_y, 279, track_y + track_size), c->colors.panel, CLR_INVALID, 5);
    occ_panel(c, OCC_RECT(270, thumb_y, 278, thumb_y + thumb_size),
             c->dark ? c->colors.muted : OCC_RGB(140, 145, 153), CLR_INVALID, 4);
    docs->jump = OCC_RECT(103, top + 240, 287, top + 240 + c->control_height);
    draw_date_field(c, docs->jump, &docs->journal_day);
    return docs->jump.bottom + 11;
}

static void draw_index(occ_docs* docs, occ_canvas* c, i32 top) {
    occ_panel(c, OCC_RECT(33, top, 307, c->height - 33), c->colors.surface, c->colors.border, 11);
    memset(docs->row, 0, sizeof(docs->row));
    docs->jump = docs->day_area = docs->disclosure = (occ_rect){0};
    docs->section[0] = OCC_RECT(65, top + 8, 300, top + 36);
    draw_index_row(c, docs->section[0], L"Personal", false, docs->personal ? L"◢" : L"▸", 0);
    i32 y = top + 36;

    if (docs->personal) {
        for (occ_doc_page page = OCC_DOC_JOURNAL; page < OCC_DOC_DASHBOARD; ++page) {
            i32 row_top = y - (page == OCC_DOC_TIMESHEET ? 1 : 0);
            docs->row[page] = OCC_RECT(84, row_top, 299, row_top + 28);
            draw_index_row(c, docs->row[page], occ_doc_labels[page], docs->page == page,
                           page == OCC_DOC_JOURNAL ? (docs->journal ? L"◢" : L"▸") : NULL,
                           page == OCC_DOC_JOURNAL ? 50 : 69);
            if (page == OCC_DOC_JOURNAL) {
                docs->disclosure = OCC_RECT(63, y, 83, y + 28);
            }

            y += 29;
            if (page == OCC_DOC_JOURNAL && docs->journal) {
                y = draw_journal_days(docs, c, y + 8);
            }
        }
    }

    docs->section[1] = OCC_RECT(65, y, 300, y + 28);
    draw_index_row(c, docs->section[1], L"Company", false, docs->company ? L"◢" : L"▸", 0);
    y += 27;
    if (docs->company) {
        for (occ_doc_page page = OCC_DOC_DASHBOARD; page < OCC_DOC_COUNT; ++page) {
            docs->row[page] = OCC_RECT(84, y, 299, y + 28);
            draw_index_row(c, docs->row[page], occ_doc_labels[page], docs->page == page, NULL, 76);
            y += 29;
        }
    }
}

void occ_docs_draw(occ_docs* docs, occ_canvas* c) {
    if (!docs) {
        return;
    }
    if (c->width < 400) {
        occ_docs_edit_layout(docs, c, (occ_rect){0});
        return;
    }

    i32 top = 66 + c->control_height - 32;
    i32 right = c->width - 33;
    i32 edit_top = top + 47;
    draw_index(docs, c, top);

    wchar_t heading[128];
    const wchar_t* title = occ_doc_labels[docs->page];
    if (docs->page == OCC_DOC_JOURNAL &&
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &docs->journal_day, NULL, heading, 128, NULL)) {
        title = heading;
    }

    occ_text(c, OCC_RECT(325, top, right, edit_top - 8), title, c->colors.ink[OCC_DOCS],
             c->body_size + 12, FW_SEMIBOLD, DT_LEFT);
    docs->page_date = docs->files = docs->notes_toggle = docs->snapshot_list = (occ_rect){0};
    if (docs->page == OCC_DOC_EVENTS || docs->page == OCC_DOC_TIMESHEET || docs->page == OCC_DOC_TIMESHEETS) {
        docs->page_date = OCC_RECT(325, edit_top, 509, edit_top + c->control_height);
        draw_date_field(c, docs->page_date, &docs->page_day);
        edit_top = docs->page_date.bottom + 12;
    }
    if (docs->page == OCC_DOC_TIMESHEET) {
        occ_docs_draw_timesheet(docs, c);
        return;
    }
    if (docs->page == OCC_DOC_DOCUMENTS) {
        i32 rows = docs->file_count < 7 ? (i32)docs->file_count : 7;
        if (rows) {
            docs->files = OCC_RECT(325, edit_top, right, edit_top + rows * 28 + 8);
            occ_panel(c, docs->files, c->colors.surface, c->colors.border, 8);
            for (size_t row = 0; row < (size_t)rows && row + docs->file_scroll < docs->file_count; ++row) {
                i32 y = edit_top + 4 + (i32)row * 28;
                size_t index = row + docs->file_scroll;
                occ_rect area = OCC_RECT(331, y, right - 6, y + 28);
                if (index == docs->selected_file) {
                    occ_panel(c, area, c->colors.panel, CLR_INVALID, 6);
                }

                area.left += 8;
                occ_text(c, area, docs->documents[index], c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);
            }
        }

        edit_top += rows ? rows * 28 + 16 : 0;
    }

    docs->save = OCC_RECT(325, c->height - 39 - c->control_height, 419, c->height - 39);
    i32 bottom = docs->page == OCC_DOC_DOCUMENTS ? c->height - 73 : docs->save.top - 34;
    occ_rect editor = OCC_RECT(325, edit_top, right, bottom);
    COLORREF fill = docs->empty && !docs->read_only ? c->colors.panel : c->colors.surface;
    occ_panel(c, editor, fill, c->colors.border, 8);
    if (editor.bottom > editor.top + 18) {
        // The rounded field's horizontal stroke straddles the outer pixel edge.
        COLORREF bases[] = {c->colors.surface, fill};
        const i32 coverage[] = {38, 29};
        for (size_t index = 0; index < sizeof(bases) / sizeof(*bases); ++index) {
            COLORREF base = bases[index], stroke = c->colors.border;
            i32 a = coverage[index], b = 100 - a;
            COLORREF soft = OCC_RGB((a * GetRValue(stroke) + b * GetRValue(base) + 50) / 100,
                                   (a * GetGValue(stroke) + b * GetGValue(base) + 50) / 100,
                                   (a * GetBValue(stroke) + b * GetBValue(base) + 50) / 100);
            if (index == 1 && !c->dark && fill == c->colors.panel) {
                soft = OCC_RGB(233, 235, 239);
            }

            i32 y = editor.top - 1 + (i32)index;
            occ_panel(c, OCC_RECT(editor.left + 8, y, editor.right - 8, y + 1), soft, CLR_INVALID, 0);
            y = editor.bottom - 1 - (i32)index;
            occ_panel(c, OCC_RECT(editor.left + 8, y, editor.right - 8, y + 1), soft, CLR_INVALID, 0);
        }
    }

    occ_docs_edit_layout(docs, c, editor);
    occ_text(c, OCC_RECT(325, bottom + 4, right, bottom + 30), docs->status,
             c->colors.muted, c->body_size, FW_NORMAL, DT_LEFT);
    if (docs->page != OCC_DOC_DOCUMENTS) {
        occ_button(c, docs->save, L"Save page", OCC_ACTION_DOCS, 0, docs->dirty, false);
    }
}
