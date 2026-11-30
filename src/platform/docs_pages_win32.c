/*
 ** docs_pages_win32.c - 5 functions.
 ** document_compare - Order native document names case insensitively.
 ** occ_docs_document_list - List readable text previews without opening files.
 ** occ_docs_document_open - Load one read-only text-file preview.
 ** occ_docs_save_pending - Keep successful writes separate from dirty edits.
 ** occ_docs_open_page - Open a journal, notes page, or documents list.
 ** See also: docs_internal_win32.h, docs_storage_win32.c.
 */
#include "docs_internal_win32.h"
#include <shlobj.h>
#include <stdlib.h>
#include <wchar.h>

const wchar_t* const occ_doc_labels[OCC_DOC_COUNT] = {
    L"Journal", L"Documents", L"Timesheet", L"Dashboard", L"Events", L"Contacts",
    L"Employees", L"Holidays", L"Timesheets", L"Requests", L"Approvals"
};

static int document_compare(const void* left, const void* right) {
    return _wcsicmp(left, right);
}

void occ_docs_document_list(occ_docs* docs) {
    docs->file_count = docs->file_scroll = 0;
    docs->selected_file = SIZE_MAX;
    if (docs->fixture) {
        wcscpy(docs->documents[0], L"Sprint handoff.txt");
        docs->file_count = 1;
        return;
    }

    if (FAILED(SHGetFolderPathW(docs->owner, CSIDL_PERSONAL, NULL, SHGFP_TYPE_CURRENT, docs->documents_folder))) {
        return;
    }

    wchar_t pattern[OCC_DOCS_PATH];
    i32 length = swprintf(pattern, OCC_DOCS_PATH, L"%ls\\*", docs->documents_folder);
    if (length < 0 || length >= OCC_DOCS_PATH) {
        return;
    }

    WIN32_FIND_DATAW entry;
    HANDLE search = FindFirstFileW(pattern, &entry);
    if (search == INVALID_HANDLE_VALUE) {
        return;
    }

    do {
        if (entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) {
            continue;
        }

        const wchar_t* extension = wcsrchr(entry.cFileName, L'.');
        if (extension && (_wcsicmp(extension, L".txt") == 0 || _wcsicmp(extension, L".md") == 0 ||
            _wcsicmp(extension, L".csv") == 0 || _wcsicmp(extension, L".log") == 0 || _wcsicmp(extension, L".json") == 0)) {
            wcscpy(docs->documents[docs->file_count++], entry.cFileName);
        }
    } while (docs->file_count < OCC_DOCS_FILES && FindNextFileW(search, &entry));

    FindClose(search);
    qsort(docs->documents, docs->file_count, sizeof(docs->documents[0]), document_compare);
}

bool occ_docs_document_open(occ_docs* docs, size_t index) {
    if (index >= docs->file_count) {
        return false;
    }

    docs->selected_file = index;
    wchar_t path[OCC_DOCS_PATH], *text = NULL;
    i32 length = swprintf(path, OCC_DOCS_PATH, L"%ls\\%ls", docs->documents_folder, docs->documents[index]);
    bool readable = docs->fixture || (length >= 0 && length < OCC_DOCS_PATH &&
        occ_docs_read_text(path, &text) && text != NULL);

    SetWindowTextW(docs->editor, docs->fixture ? L"Sample workspace document." : text ? text : L"");
    free(text);
    if (readable) {
        swprintf(docs->status, 128, L"%.127ls", docs->documents[index]);
    } else {
        wcscpy(docs->status, L"The document could not be opened. Text previews are limited to 1 MB.");
    }

    return readable;
}

bool occ_docs_save_pending(occ_docs* docs) {
    if (!docs || !docs->dirty) {
        return true;
    }
    if (!docs->fixture && !occ_docs_write_text(docs)) {
        wcscpy(docs->status, L"The page could not be saved.");
        InvalidateRect(docs->owner, NULL, FALSE);
        return false;
    }

    docs->dirty = false;
    docs->did_save = true;
    docs->empty = GetWindowTextLengthW(docs->editor) == 0;
    wcscpy(docs->status, L"Saved.");
    InvalidateRect(docs->owner, NULL, FALSE);
    return true;
}

bool occ_docs_open_page(occ_docs* docs, occ_doc_page page) {
    if (!occ_docs_save_pending(docs)) {
        return false;
    }

    if (docs->page == OCC_DOC_TIMESHEET && page != OCC_DOC_TIMESHEET) {
        occ_docs_snapshot_select(docs, SIZE_MAX);
    }

    docs->page = page;
    docs->loading = true;
    docs->did_save = false;
    docs->read_only = page == OCC_DOC_DOCUMENTS;
    docs->status[0] = 0;
    wchar_t* text = NULL;
    bool readable = occ_docs_page_name(docs) &&
        (docs->fixture || docs->read_only || occ_docs_read_text(docs->page_path, &text));
    const wchar_t* body = text ? text : L"";
    if (docs->fixture && page == OCC_DOC_TIMESHEET) {
        body = L"Updated notes fixture";
    }

    docs->empty = !*body;
    if (!readable) {
        docs->read_only = true;
        wcscpy(docs->status, L"The page could not be opened.");
    } else if (page == OCC_DOC_DOCUMENTS) {
        occ_docs_document_list(docs);
        wcscpy(docs->status, L"Choose a text file to preview from your Windows Documents folder.");
    } else if (docs->empty && page != OCC_DOC_TIMESHEET) {
        wcscpy(docs->status, L"Empty page");
    }
    if (page == OCC_DOC_TIMESHEET) {
        occ_docs_timesheet_load(docs);
    }

    SetWindowTextW(docs->editor, body);
    SendMessageW(docs->editor, EM_SETREADONLY, docs->read_only, 0);
    free(text);
    docs->loading = false;
    InvalidateRect(docs->owner, NULL, FALSE);
    return true;
}
