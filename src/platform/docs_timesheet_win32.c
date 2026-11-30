/*
 ** docs_timesheet_win32.c - 4 functions.
 ** occ_docs_read_secret - Read a bounded record encrypted by Windows DPAPI.
 ** time_text - Format a saved wall-clock time with the desktop locale.
 ** apply_ledger - Extract attendance times and the first saved description.
 ** occ_docs_timesheet_load - Open the selected date's attendance record.
 ** See also: docs_internal_win32.h, docs_timesheet_view_win32.c, data_json.h.
 */
#include "docs_internal_win32.h"
#include "data_json.h"
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

char* occ_docs_read_secret(const wchar_t* path, DWORD limit, size_t* length) {
    *length = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                             NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return NULL;
    }

    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 1 || size.QuadPart > limit) {
        CloseHandle(file);
        return NULL;
    }

    DATA_BLOB sealed = {(DWORD)size.QuadPart, malloc((size_t)size.QuadPart)}, plain = {0};
    DWORD read = 0;
    char* text = NULL;
    if (sealed.pbData && ReadFile(file, sealed.pbData, sealed.cbData, &read, NULL) && read == sealed.cbData &&
        CryptUnprotectData(&sealed, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &plain)) {
        if (plain.cbData <= limit) {
            text = calloc((size_t)plain.cbData + 1, 1);
            if (text) {
                memcpy(text, plain.pbData, plain.cbData);
                *length = plain.cbData;
            }
        }

        SecureZeroMemory(plain.pbData, plain.cbData);
        LocalFree(plain.pbData);
    }

    free(sealed.pbData);
    CloseHandle(file);
    return text;
}

static void time_text(wchar_t* buffer, const wchar_t* label, const data_json* data, size_t token) {
    wchar_t formatted[32];
    SYSTEMTIME time = {0};
    char* value = data_json_string(data, token);
    const char* delimiter = value ? strchr(value, 'T') : NULL;
    if (delimiter && sscanf(delimiter + 1, "%2hu:%2hu", &time.wHour, &time.wMinute) == 2 &&
        time.wHour <= 23 && time.wMinute <= 59 &&
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &time, NULL, formatted, 32)) {
        swprintf(buffer, 64, L"%ls  %ls", label, formatted);
    }

    free(value);
}

static void apply_ledger(occ_docs* docs, const char* json) {
    data_json data;
    if (!data_json_parse(&data, json)) {
        return;
    }

    size_t starts = data_json_field(&data, 0, "Starts");
    if (starts != DATA_JSON_NONE && data.tokens[starts].kind == DATA_JSON_ARRAY && starts + 1 < data.tokens[starts].after) {
        time_text(docs->first, L"First IN", &data, starts + 1);
        docs->has_timesheet = true;
        size_t resume = data.tokens[starts + 1].after;
        if (resume < data.tokens[starts].after) {
            time_text(docs->resume, L"Resumed IN", &data, resume);
        }
    }

    time_text(docs->last, L"OUT", &data, data_json_field(&data, 0, "LastActivity"));
    occ_docs_read_frames(docs, &data, data_json_field(&data, 0, "Frames"));

    data_json_free(&data);
}

void occ_docs_timesheet_load(occ_docs* docs) {
    occ_docs_snapshot_select(docs, SIZE_MAX);
    docs->frame_count = docs->frame_scroll = 0;
    docs->has_timesheet = docs->has_snapshot = false;
    wcscpy(docs->first, L"First IN  —");
    wcscpy(docs->last, L"OUT  —");
    docs->resume[0] = docs->snapshot_description[0] = 0;
    wcscpy(docs->snapshot_folder, docs->data_root);
    if (docs->fixture) {
        DWORD length = GetEnvironmentVariableW(L"OCCUPATION_NATIVE_TIMESHEET_FIXTURE",
                                              docs->snapshot_folder, OCC_DOCS_PATH);
        if (!length || length >= OCC_DOCS_PATH) {
            wcscpy(docs->first, L"First IN  9:00 AM");
            wcscpy(docs->resume, L"Resumed IN  10:00 AM");
            wcscpy(docs->last, L"OUT  10:01 AM");
            wcscpy(docs->snapshot_description,
                L"The workspace shows an outline and two action items in the planning document.");
            docs->has_timesheet = docs->has_snapshot = true;
            return;
        }
    }

    wchar_t path[OCC_DOCS_PATH];
    SYSTEMTIME day = docs->page_day;
    i32 length = swprintf(path, OCC_DOCS_PATH, L"%ls\\timesheet-%04u-%02u-%02u.secret",
                          docs->snapshot_folder, (u32)day.wYear, (u32)day.wMonth, (u32)day.wDay);
    if (length < 0 || length >= OCC_DOCS_PATH) {
        return;
    }

    size_t length_bytes = 0;
    char* text = occ_docs_read_secret(path, OCC_DOCS_TEXT, &length_bytes);
    if (text) {
        apply_ledger(docs, text);
        SecureZeroMemory(text, length_bytes);
        free(text);
    }
    if (docs->frame_count) {
        occ_docs_snapshot_select(docs, 0);
        docs->has_snapshot = true;
    }
}
