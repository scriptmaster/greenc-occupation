/*
 ** docs_editor_win32.c - 5 functions.
 ** occ_docs_create - Initialize the document cursor, storage scope, and editor.
 ** occ_docs_destroy - Destroy document controls and owned resources.
 ** occ_docs_visibility - Hide document controls when the workspace switches page.
 ** occ_docs_command - Record edits performed by the native text control.
 ** occ_docs_control_color - Match the child edit control to the workspace palette.
 ** See also: occupation_docs.h, docs_internal_win32.h, docs_editor_layout_win32.c.
 */
#include "docs_internal_win32.h"
#include <stdlib.h>
#include <wchar.h>

occ_docs* occ_docs_create(HWND owner, const wchar_t* data_root, bool fixture) {
    occ_docs* docs = calloc(1, sizeof(*docs));
    if (!docs) {
        return NULL;
    }

    docs->owner = owner;
    docs->fixture = fixture;
    docs->personal = docs->company = docs->journal = docs->notes = true;
    docs->selected_file = SIZE_MAX;
    FILETIME started;
    GetSystemTimeAsFileTime(&started);
    ULARGE_INTEGER ticks = {.LowPart = started.dwLowDateTime, .HighPart = started.dwHighDateTime};
    docs->attendance_start = ticks.QuadPart;
    if (data_root && *data_root && wcslen(data_root) < OCC_DOCS_PATH - 32) {
        wcscpy(docs->data_root, data_root);
        (void)swprintf(docs->folder, OCC_DOCS_PATH, L"%ls\\Docs", data_root);
    } else if (!fixture) {
        occ_docs_destroy(docs);
        return NULL;
    }

    docs->editor = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
        0, 0, 1, 1, owner, NULL, GetModuleHandleW(NULL), NULL);
    if (!docs->editor || !occ_docs_days(docs)) {
        occ_docs_destroy(docs);
        return NULL;
    }

    SendMessageW(docs->editor, EM_LIMITTEXT, OCC_DOCS_TEXT, 0);
    INITCOMMONCONTROLSEX controls = { .dwSize = sizeof(controls), .dwICC = ICC_DATE_CLASSES };
    if (InitCommonControlsEx(&controls)) {
        docs->calendar = CreateWindowExW(0, MONTHCAL_CLASSW, L"", WS_CHILD | WS_BORDER | WS_TABSTOP,
                                         0, 0, 1, 1, owner, NULL, GetModuleHandleW(NULL), NULL);
    }

    (void)occ_docs_open_page(docs, OCC_DOC_JOURNAL);
    return docs;
}

void occ_docs_destroy(occ_docs* docs) {
    if (!docs) {
        return;
    }
    if (docs->calendar) {
        DestroyWindow(docs->calendar);
    }
    if (docs->editor) {
        DestroyWindow(docs->editor);
    }
    if (docs->font) {
        DeleteObject(docs->font);
    }
    if (docs->edit_brush) {
        DeleteObject(docs->edit_brush);
    }
    if (docs->snapshot) {
        DeleteObject(docs->snapshot);
    }

    free(docs->days);
    free(docs);
}

void occ_docs_visibility(occ_docs* docs, bool visible) {
    if (!docs || docs->visible == visible) {
        return;
    }

    docs->visible = visible;
    if (!visible) {
        ShowWindow(docs->editor, SW_HIDE);
        if (docs->calendar) {
            ShowWindow(docs->calendar, SW_HIDE);
        }
    }
}

bool occ_docs_command(occ_docs* docs, HWND control, u32 notification) {
    if (!docs || control != docs->editor) {
        return false;
    }

    if (notification == EN_CHANGE && !docs->loading && !docs->read_only) {
        docs->dirty = true;
        docs->empty = GetWindowTextLengthW(docs->editor) == 0;
        docs->status[0] = 0;
        InvalidateRect(docs->owner, NULL, FALSE);
    }

    return true;
}

LRESULT occ_docs_control_color(occ_docs* docs, HDC dc, HWND control) {
    if (!docs || control != docs->editor || !docs->edit_brush) {
        return 0;
    }

    SetTextColor(dc, docs->edit_text);
    SetBkColor(dc, docs->edit_background);
    return (LRESULT)docs->edit_brush;
}
