/*
 ** docs_dates_win32.c - 5 functions.
 ** date_key - Turn a calendar date into an ordered key.
 ** occ_docs_date_index - Find or add a journal date to the ordered index.
 ** add_recent_days - Add the ninety most recent calendar dates.
 ** saved_days - Include older saved journal pages in the index.
 ** occ_docs_days - Initialize the calendar dates without reading fixture user data.
 ** See also: docs_internal_win32.h, docs_storage_win32.c.
 */
#include "docs_internal_win32.h"
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static u32 date_key(SYSTEMTIME value) {
    return (u32)value.wYear * 10000 + (u32)value.wMonth * 100 + value.wDay;
}

size_t occ_docs_date_index(occ_docs* docs, SYSTEMTIME date) {
    u32 key = date_key(date);
    size_t index = 0;
    while (index < docs->day_count && date_key(docs->days[index]) > key) {
        ++index;
    }
    if (index < docs->day_count && date_key(docs->days[index]) == key) {
        return index;
    }
    if (docs->day_count >= 32768) {
        return SIZE_MAX;
    }

    SYSTEMTIME* days = realloc(docs->days, (docs->day_count + 1) * sizeof(*days));
    if (!days) {
        return SIZE_MAX;
    }

    docs->days = days;
    memmove(days + index + 1, days + index, (docs->day_count - index) * sizeof(*days));
    days[index] = date;
    ++docs->day_count;
    return index;
}

static bool add_recent_days(occ_docs* docs) {
    FILETIME time;
    if (!SystemTimeToFileTime(&docs->journal_day, &time)) {
        return false;
    }

    ULARGE_INTEGER ticks = {.LowPart = time.dwLowDateTime, .HighPart = time.dwHighDateTime};
    const u64 day_ticks = UINT64_C(864000000000);
    for (size_t offset = 0; offset < 90; ++offset) {
        SYSTEMTIME date;
        FILETIME entry = {.dwLowDateTime = ticks.LowPart, .dwHighDateTime = ticks.HighPart};
        if (!FileTimeToSystemTime(&entry, &date) || occ_docs_date_index(docs, date) == SIZE_MAX) {
            return false;
        }
        if (ticks.QuadPart < day_ticks) {
            break;
        }

        ticks.QuadPart -= day_ticks;
    }

    return true;
}

static void saved_days(occ_docs* docs) {
    wchar_t pattern[OCC_DOCS_PATH];
    i32 length = swprintf(pattern, OCC_DOCS_PATH, L"%ls\\Personal-Journal-*.txt", docs->folder);
    if (length < 0 || length >= OCC_DOCS_PATH) {
        return;
    }

    WIN32_FIND_DATAW entry;
    HANDLE search = FindFirstFileW(pattern, &entry);
    if (search == INVALID_HANDLE_VALUE) {
        return;
    }

    do {
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            continue;
        }

        SYSTEMTIME date = {0};
        FILETIME time;
        const wchar_t* prefix = L"Personal-Journal-";
        wchar_t suffix[8] = {0};
        if (wcsncmp(entry.cFileName, prefix, wcslen(prefix)) == 0 &&
            swscanf(entry.cFileName + wcslen(prefix), L"%4hu-%2hu-%2hu%7ls",
                    &date.wYear, &date.wMonth, &date.wDay, suffix) == 4 &&
            wcslen(entry.cFileName) == wcslen(prefix) + 14 &&
            wcscmp(suffix, L".txt") == 0 && SystemTimeToFileTime(&date, &time)) {
            (void)occ_docs_date_index(docs, date);
        }
    } while (FindNextFileW(search, &entry));

    FindClose(search);
}

bool occ_docs_days(occ_docs* docs) {
    GetLocalTime(&docs->journal_day);
    if (docs->fixture) {
        docs->journal_day = (SYSTEMTIME){.wYear = 2026, .wMonth = 11, .wDay = 23};
    }
    docs->journal_day.wHour = docs->journal_day.wMinute = docs->journal_day.wSecond = docs->journal_day.wMilliseconds = 0;
    docs->page_day = docs->journal_day;
    if (!add_recent_days(docs)) {
        return false;
    }
    if (!docs->fixture) {
        saved_days(docs);
    }

    return true;
}
