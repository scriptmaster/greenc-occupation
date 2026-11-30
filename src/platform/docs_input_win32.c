/*
 ** docs_input_win32.c - 5 functions.
 ** show_calendar - Open the native month calendar beside its date field.
 ** select_date - Change the selected day after saving the current note.
 ** occ_docs_notify - Apply a date selection from the child calendar.
 ** occ_docs_wheel - Scroll dates or documents without changing the current page.
 ** occ_docs_click - Dispatch workspace navigation and save gestures.
 ** See also: occupation_docs.h, docs_view_win32.c.
 */
#include "docs_internal_win32.h"

static void show_calendar(occ_docs* docs, bool journal) {
    if (!docs->calendar) {
        return;
    }

    docs->calendar_journal = journal;
    occ_rect field = journal ? docs->jump : docs->page_date;
    SYSTEMTIME* date = journal ? &docs->journal_day : &docs->page_day;
    SendMessageW(docs->calendar, MCM_SETCURSEL, 0, (LPARAM)date);
    RECT size;
    if (SendMessageW(docs->calendar, MCM_GETMINREQRECT, 0, (LPARAM)&size)) {
        RECT client;
        GetClientRect(docs->owner, &client);
        i32 height = size.bottom - size.top + 2;
        i32 top = field.bottom + height <= client.bottom ? field.bottom : field.top - height;
        SetWindowPos(docs->calendar, HWND_TOP, field.left, top, size.right - size.left + 2, height, SWP_SHOWWINDOW);
        SetFocus(docs->calendar);
    }
}

static bool select_date(occ_docs* docs, bool journal, SYSTEMTIME date) {
    if (!occ_docs_save_pending(docs)) {
        return false;
    }
    if (journal) {
        size_t index = occ_docs_date_index(docs, date);
        if (index == SIZE_MAX) {
            return false;
        }

        docs->journal_day = date;
        if (index < docs->day_scroll) {
            docs->day_scroll = index;
        } else if (index >= docs->day_scroll + 7) {
            docs->day_scroll = index - 6;
        }
    } else {
        docs->page_day = date;
    }

    return occ_docs_open_page(docs, journal ? OCC_DOC_JOURNAL : docs->page);
}

bool occ_docs_notify(occ_docs* docs, const NMHDR* notification) {
    if (!docs || !notification || notification->hwndFrom != docs->calendar) {
        return false;
    }
    if (notification->code == (UINT)MCN_SELECT) {
        const NMSELCHANGE* selection = (const NMSELCHANGE*)notification;
        (void)select_date(docs, docs->calendar_journal, selection->stSelStart);
        ShowWindow(docs->calendar, SW_HIDE);
    }

    return true;
}

bool occ_docs_wheel(occ_docs* docs, i32 x, i32 y, i32 delta) {
    if (!docs || !docs->visible || !delta) {
        return false;
    }

    bool journal = occ_contains(docs->day_area, x, y);
    if (occ_contains(docs->snapshot_list, x, y) && docs->frame_count) {
        if (delta > 0 && docs->frame_scroll > 0) {
            --docs->frame_scroll;
        } else if (delta < 0 && docs->frame_scroll + 1 < docs->frame_count) {
            ++docs->frame_scroll;
        }

        InvalidateRect(docs->owner, NULL, FALSE);
        return true;
    }

    if (!journal && !occ_contains(docs->files, x, y)) {
        return false;
    }

    size_t* scroll = journal ? &docs->day_scroll : &docs->file_scroll;
    size_t count = journal ? docs->day_count : docs->file_count;
    i32 relative = (i32)*scroll - (delta > 0 ? 3 : -3);
    i32 max_scroll = count > 7 ? (i32)(count - 7) : 0;
    *scroll = (size_t)(relative < 0 ? 0 : relative > max_scroll ? max_scroll : relative);
    InvalidateRect(docs->owner, NULL, FALSE);
    return true;
}

bool occ_docs_click(occ_docs* docs, i32 x, i32 y) {
    if (!docs || !docs->visible) {
        return false;
    }
    if (docs->calendar && IsWindowVisible(docs->calendar)) {
        ShowWindow(docs->calendar, SW_HIDE);
    }
    if (occ_contains(docs->jump, x, y) || occ_contains(docs->page_date, x, y)) {
        show_calendar(docs, occ_contains(docs->jump, x, y));
        return true;
    }
    if (occ_contains(docs->day_area, x, y)) {
        if (x >= 269 && docs->day_count > 7) {
            i32 position = y - docs->day_area.top;
            docs->day_scroll = ((size_t)position * (docs->day_count - 7)) / 231;
            InvalidateRect(docs->owner, NULL, FALSE);
        } else if (y >= docs->day_area.top + 7) {
            size_t day = (size_t)(y - docs->day_area.top - 7) / 32 + docs->day_scroll;
            if (day < docs->day_count) {
                (void)select_date(docs, true, docs->days[day]);
            }
        }

        return true;
    }
    if (occ_contains(docs->files, x, y) && y >= docs->files.top + 4) {
        size_t file = (size_t)(y - docs->files.top - 4) / 28 + docs->file_scroll;
        (void)occ_docs_document_open(docs, file);
        InvalidateRect(docs->owner, NULL, FALSE);
        return true;
    }
    if (occ_contains(docs->snapshot_list, x, y)) {
        for (size_t index = 0; index < docs->frame_count; ++index) {
            if (occ_contains(docs->snapshot_rows[index], x, y)) {
                occ_docs_snapshot_select(docs, index);
                InvalidateRect(docs->owner, NULL, FALSE);
                break;
            }
        }

        return true;
    }
    if (occ_contains(docs->save, x, y) && docs->dirty && !docs->read_only) {
        (void)occ_docs_save_pending(docs);
        return true;
    }

    if (occ_contains(docs->notes_toggle, x, y)) {
        docs->notes = !docs->notes;
    } else if (occ_contains(docs->disclosure, x, y)) {
        docs->journal = !docs->journal;
    } else if (occ_contains(OCC_RECT(43, docs->section[0].top, 300, docs->section[0].bottom), x, y)) {
        docs->personal = !docs->personal;
    } else if (occ_contains(OCC_RECT(43, docs->section[1].top, 300, docs->section[1].bottom), x, y)) {
        docs->company = !docs->company;
    } else {
        for (occ_doc_page page = OCC_DOC_JOURNAL; page < OCC_DOC_COUNT; ++page) {
            if (occ_contains(docs->row[page], x, y)) {
                (void)occ_docs_open_page(docs, page);
                return true;
            }
        }

        return false;
    }

    InvalidateRect(docs->owner, NULL, FALSE);
    return true;
}
