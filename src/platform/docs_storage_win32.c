/*
 ** docs_storage_win32.c - 5 functions.
 ** occ_docs_page_name - Build the path used by the previous Docs release.
 ** decode_text - Decode UTF-8 or BOM-marked little-endian UTF-16.
 ** occ_docs_read_text - Read a local note or preview with a one megabyte limit.
 ** occ_docs_replace_file - Flush a sibling temporary file before replacing a local record.
 ** occ_docs_write_text - Copy editor text into an atomic page update.
 ** See also: docs_internal_win32.h, docs_pages_win32.c.
 */
#include "docs_internal_win32.h"
#include <objbase.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

bool occ_docs_page_name(occ_docs* docs) {
    if (docs->page == OCC_DOC_DOCUMENTS) {
        docs->page_path[0] = 0;
        return true;
    }

    const wchar_t* section = docs->page < OCC_DOC_DASHBOARD ? L"Personal" : L"Company";
    const wchar_t* label = occ_doc_labels[docs->page];
    SYSTEMTIME date = docs->page == OCC_DOC_JOURNAL ? docs->journal_day : docs->page_day;
    bool dated = docs->page == OCC_DOC_JOURNAL || docs->page == OCC_DOC_TIMESHEET ||
        docs->page == OCC_DOC_EVENTS || docs->page == OCC_DOC_TIMESHEETS;
    i32 length = dated
        ? swprintf(docs->page_path, OCC_DOCS_PATH, L"%ls\\%ls-%ls-%04u-%02u-%02u.txt",
                   docs->folder, section, label, (u32)date.wYear, (u32)date.wMonth, (u32)date.wDay)
        : swprintf(docs->page_path, OCC_DOCS_PATH, L"%ls\\%ls-%ls.txt", docs->folder, section, label);
    if (length < 0 || length >= OCC_DOCS_PATH) {
        docs->page_path[0] = 0;
        return false;
    }

    return true;
}

static wchar_t* decode_text(const char* bytes, i32 length) {
    if (length >= 2 && (u8)bytes[0] == 255 && (u8)bytes[1] == 254) {
        i32 byte_count = length - 2;
        if (byte_count % 2) {
            return NULL;
        }

        wchar_t* result = calloc((size_t)byte_count / sizeof(wchar_t) + 1, sizeof(wchar_t));
        if (result) {
            memcpy(result, bytes + 2, (size_t)byte_count);
        }

        return result;
    }

    if (length >= 3 && (u8)bytes[0] == 239 && (u8)bytes[1] == 187 && (u8)bytes[2] == 191) {
        bytes += 3;
        length -= 3;
    }

    i32 count = length == 0 ? 0 : MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, length, NULL, 0);
    if (length && !count) {
        return NULL;
    }

    wchar_t* result = calloc((size_t)count + 1, sizeof(wchar_t));
    if (result && count && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, length, result, count) != count) {
        free(result);
        result = NULL;
    }

    return result;
}

bool occ_docs_read_text(const wchar_t* path, wchar_t** text) {
    *text = NULL;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                             NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }

    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > OCC_DOCS_TEXT) {
        CloseHandle(file);
        return false;
    }

    DWORD length = (DWORD)size.QuadPart, read = 0;
    char* bytes = malloc((size_t)length + 1);
    if (bytes && ReadFile(file, bytes, length, &read, NULL) && read == length) {
        *text = decode_text(bytes, (i32)length);
    }

    free(bytes);
    CloseHandle(file);
    return *text != NULL;
}

bool occ_docs_replace_file(const wchar_t* folder, const wchar_t* path, const void* bytes, DWORD size) {
    wchar_t temporary[OCC_DOCS_PATH];
    GUID key;
    wchar_t guid[39];
    if (!CreateDirectoryW(folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        return false;
    }
    if (CoCreateGuid(&key) != S_OK || !StringFromGUID2(&key, guid, (i32)(sizeof(guid) / sizeof(*guid)))) {
        return false;
    }

    i32 formatted = swprintf(temporary, OCC_DOCS_PATH, L"%ls\\%ls.tmp", folder, guid);
    if (formatted < 0 || formatted >= OCC_DOCS_PATH) {
        return false;
    }

    HANDLE file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD written = 0;
    bool saved = WriteFile(file, bytes, size, &written, NULL) && written == size && FlushFileBuffers(file);
    saved = CloseHandle(file) && saved;
    if (saved) {
        saved = MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
    if (!saved) {
        DeleteFileW(temporary);
    }

    return saved;
}

bool occ_docs_write_text(occ_docs* docs) {
    i32 count = GetWindowTextLengthW(docs->editor);
    if (!docs->page_path[0] || count < 0 || count > OCC_DOCS_TEXT) {
        return false;
    }

    wchar_t* wide = calloc((size_t)count + 1, sizeof(wchar_t));
    if (!wide) {
        return false;
    }

    bool saved = false;
    if (GetWindowTextW(docs->editor, wide, count + 1) == count) {
        i32 size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, NULL, 0, NULL, NULL);
        if (size > 0 && size <= OCC_DOCS_TEXT + 1) {
            char* text = malloc((size_t)size);
            if (text && WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, text, size, NULL, NULL) == size) {
                saved = occ_docs_replace_file(docs->folder, docs->page_path, text, (DWORD)(size - 1));
            }

            free(text);
        }
    }

    free(wide);
    return saved;
}
