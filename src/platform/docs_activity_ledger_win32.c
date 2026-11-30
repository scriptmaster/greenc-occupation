/*
 ** docs_activity_ledger_win32.c - 5 functions.
 ** format_activity - Describe a UTC activity sample in its timezone.
 ** update_ledger - Change attendance while preserving existing snapshot metadata.
 ** save_ledger - Protect and atomically replace the local attendance ledger.
 ** commit_day - Update the protected ledger under its sibling writer lock.
 ** occ_docs_commit_activity - Persist one observed input time for its local date.
 ** See also: docs_internal_win32.h, docs_activity_win32.c.
 */
#include "docs_internal_win32.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wincrypt.h>

static bool format_activity(u64 utc_ticks, char date[11], char stamp[40]) {
    ULARGE_INTEGER value = {.QuadPart = utc_ticks};
    FILETIME utc_file = {.dwLowDateTime = value.LowPart, .dwHighDateTime = value.HighPart}, local_file, normalized;
    SYSTEMTIME utc, local;
    if (!FileTimeToSystemTime(&utc_file, &utc) || !SystemTimeToTzSpecificLocalTimeEx(NULL, &utc, &local) ||
        !SystemTimeToFileTime(&local, &local_file) || !SystemTimeToFileTime(&utc, &normalized) || local.wYear > 9999) {
        return false;
    }

    value = (ULARGE_INTEGER){.LowPart = local_file.dwLowDateTime, .HighPart = local_file.dwHighDateTime};
    ULARGE_INTEGER same_precision = {.LowPart = normalized.dwLowDateTime, .HighPart = normalized.dwHighDateTime};
    const i64 ticks_per_minute = INT64_C(600000000);
    i64 difference = ((i64)value.QuadPart - (i64)same_precision.QuadPart) / ticks_per_minute;
    i32 offset = (i32)(difference < 0 ? -difference : difference);
    return snprintf(date, 11, "%04u-%02u-%02u", (u32)local.wYear, (u32)local.wMonth, (u32)local.wDay) == 10 &&
        snprintf(stamp, 40, "%sT%02u:%02u:%02u%c%02d:%02d", date, (u32)local.wHour, (u32)local.wMinute,
                 (u32)local.wSecond, difference < 0 ? '-' : '+', offset / 60, offset % 60) == 25;
}

static char* update_ledger(const char* json, const char* date, const char* stamp, u64 current, bool* unchanged) {
    data_json ledger;
    if (!data_json_parse(&ledger, json)) {
        return NULL;
    }

    size_t starts = data_json_field(&ledger, 0, "Starts");
    size_t observed = data_json_field(&ledger, 0, "LastActivity");
    char* saved_date = data_json_string(&ledger, data_json_field(&ledger, 0, "Date"));
    char* before = data_json_string(&ledger, observed);
    SYSTEMTIME wall = {0};
    i32 offset;
    u64 previous;
    bool valid = saved_date && strcmp(date, saved_date) == 0 && starts != DATA_JSON_NONE &&
        ledger.tokens[starts].kind == DATA_JSON_ARRAY && starts + 1 < ledger.tokens[starts].after &&
        occ_docs_parse_stamp(before, &wall, &offset, &previous);
    free(saved_date);
    free(before);
    if (!valid || current <= previous) {
        *unchanged = valid;
        data_json_free(&ledger);
        return NULL;
    }

    typedef struct {size_t start, end; char value[44];} activity_edit;
    activity_edit edits[2] = {{ledger.tokens[observed].start, ledger.tokens[observed].end, {0}}};
    size_t used = 1, insertion = ledger.tokens[starts].end - 1;
    snprintf(edits[0].value, sizeof(edits[0].value), "\"%s\"", stamp);
    if (current - previous >= UINT64_C(1200000000)) {
        activity_edit resume = {insertion, insertion, {0}};
        snprintf(resume.value, sizeof(resume.value), ",\"%s\"", stamp);
        if (insertion < edits[0].start) {
            edits[1] = edits[0];
            edits[0] = resume;
        } else {
            edits[1] = resume;
        }

        used = 2;
    }

    size_t source_length = strlen(json), capacity = source_length + 2 * sizeof(edits[0].value) + 1;
    char* result = capacity <= OCC_DOCS_TEXT ? malloc(capacity) : NULL;
    if (result) {
        char* out = result;
        size_t cursor = 0;
        for (size_t index = 0; index < used; ++index) {
            size_t literal = edits[index].start - cursor, replacement = strlen(edits[index].value);
            memcpy(out, json + cursor, literal);
            memcpy(out + literal, edits[index].value, replacement);
            out += literal + replacement;
            cursor = edits[index].end;
        }

        memcpy(out, json + cursor, source_length - cursor + 1);
    }

    data_json_free(&ledger);
    return result;
}

static bool save_ledger(occ_docs* docs, const wchar_t* path, const char* json) {
    DATA_BLOB plain = {(DWORD)strlen(json), (BYTE*)json}, encrypted = {0};
    if (!CryptProtectData(&plain, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) {
        return false;
    }

    bool saved = occ_docs_replace_file(docs->data_root, path, encrypted.pbData, encrypted.cbData);
    LocalFree(encrypted.pbData);
    return saved;
}

static bool commit_day(occ_docs* docs, const wchar_t* path, const char* date, const char* stamp, u64 utc_ticks) {
    size_t length = 0;
    char* before = occ_docs_read_secret(path, OCC_DOCS_TEXT, &length);
    if (!before) {
        // Refuse to overwrite a ledger that exists but cannot be decrypted or read.
        DWORD attributes = GetFileAttributesW(path), error = GetLastError();
        if (attributes != INVALID_FILE_ATTRIBUTES || (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)) {
            return false;
        }

        char new_record[192];
        snprintf(new_record, sizeof(new_record),
                 "{\"Date\":\"%s\",\"Starts\":[\"%s\"],\"LastActivity\":\"%s\",\"Frames\":[]}", date, stamp, stamp);
        return save_ledger(docs, path, new_record);
    }

    bool unchanged = false;
    char* after = strlen(before) == length ? update_ledger(before, date, stamp, utc_ticks, &unchanged) : NULL;
    SecureZeroMemory(before, length);
    free(before);
    if (!after) {
        return unchanged;
    }

    bool saved = save_ledger(docs, path, after);
    SecureZeroMemory(after, strlen(after));
    free(after);
    return saved;
}

bool occ_docs_commit_activity(occ_docs* docs, u64 utc_ticks) {
    char date[11], stamp[40];
    if (!docs || !*docs->data_root || !format_activity(utc_ticks, date, stamp)) {
        return false;
    }

    wchar_t path[OCC_DOCS_PATH], lock[OCC_DOCS_PATH], wide_date[11];
    occ_wide(wide_date, 11, date);
    i32 count = swprintf(path, OCC_DOCS_PATH, L"%ls\\timesheet-%ls.secret", docs->data_root, wide_date);
    i32 lock_count = swprintf(lock, OCC_DOCS_PATH, L"%ls\\timesheet-%ls.lock", docs->data_root, wide_date);
    if (count < 0 || count >= OCC_DOCS_PATH || lock_count < 0 || lock_count >= OCC_DOCS_PATH) {
        return false;
    }

    HANDLE writer = CreateFileW(lock, GENERIC_READ | DELETE, 0, NULL, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (writer == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool saved = commit_day(docs, path, date, stamp, utc_ticks);
    CloseHandle(writer);
    return saved;
}
