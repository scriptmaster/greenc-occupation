/*
 ** docs_snapshot_ledger_win32.c - 5 functions.
 ** read_wall_time - Read a serialized local time and its UTC offset.
 ** occ_docs_parse_stamp - Convert a serialized offset timestamp to FILETIME ticks.
 ** parse_frame - Parse the stored snapshot filename key and display labels.
 ** compare_frames - Order snapshot slots chronologically.
 ** occ_docs_read_frames - Load the selected day's bounded historical frame list.
 ** See also: docs_internal_win32.h, docs_timesheet_win32.c, docs_snapshot_win32.c.
 */
#include "docs_internal_win32.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static bool read_wall_time(const char* text, SYSTEMTIME* wall, i32* offset) {
    if (!text || strlen(text) < 20 ||
        sscanf(text, "%4hu-%2hu-%2huT%2hu:%2hu:%2hu", &wall->wYear, &wall->wMonth, &wall->wDay,
               &wall->wHour, &wall->wMinute, &wall->wSecond) != 6) {
        return false;
    }

    size_t length = strlen(text);
    if (text[length - 1] == 'Z') {
        *offset = 0;
        return true;
    }
    if (length < 25 || (text[length - 6] != '+' && text[length - 6] != '-')) {
        return false;
    }

    i32 hours, minutes;
    if (sscanf(text + length - 5, "%2d:%2d", &hours, &minutes) != 2 ||
        hours < 0 || hours > 14 || minutes < 0 || minutes > 59 || (hours == 14 && minutes)) {
        return false;
    }

    *offset = (hours * 60 + minutes) * (text[length - 6] == '-' ? -1 : 1);
    return true;
}

bool occ_docs_parse_stamp(const char* text, SYSTEMTIME* wall, i32* offset, u64* utc_ticks) {
    FILETIME file_time;
    if (!read_wall_time(text, wall, offset) || !SystemTimeToFileTime(wall, &file_time)) {
        return false;
    }

    ULARGE_INTEGER value = {.LowPart = file_time.dwLowDateTime, .HighPart = file_time.dwHighDateTime};
    i64 utc = (i64)value.QuadPart - (i64)*offset * INT64_C(600000000);
    if (utc < 0) {
        return false;
    }

    *utc_ticks = (u64)utc;
    return true;
}

static bool parse_frame(occ_doc_frame* frame, const data_json* data, size_t object) {
    char* slot = data_json_string(data, data_json_field(data, object, "Slot"));
    SYSTEMTIME time = {0};
    i32 offset = 0;
    u64 utc = 0;
    bool valid = occ_docs_parse_stamp(slot, &time, &offset, &utc);
    free(slot);
    if (!valid) {
        return false;
    }

    frame->utc_ticks = utc + UINT64_C(504911232000000000);
    i32 shift = offset < 0 ? -offset : offset;
    swprintf(frame->hour, 32, L"%02u:00  %lc%02d:%02d", (u32)time.wHour, offset < 0 ? L'-' : L'+',
             shift / 60, shift % 60);

    char* recorded = data_json_string(data, data_json_field(data, object, "RecordedAt"));
    SYSTEMTIME exact = {0};
    if (read_wall_time(recorded, &exact, &offset)) {
        time = exact;
    }

    free(recorded);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &time, NULL, frame->label, 32);
    char* description = data_json_string(data, data_json_field(data, object, "Description"));
    if (description) {
        occ_wide(frame->description, 512, description);
        SecureZeroMemory(description, strlen(description));
        free(description);
    }

    return true;
}

static int compare_frames(const void* left, const void* right) {
    const occ_doc_frame* a = left, *b = right;
    return a->utc_ticks < b->utc_ticks ? -1 : a->utc_ticks > b->utc_ticks ? 1 : 0;
}

void occ_docs_read_frames(occ_docs* docs, const data_json* data, size_t array) {
    if (array == DATA_JSON_NONE || data->tokens[array].kind != DATA_JSON_ARRAY) {
        return;
    }

    for (size_t index = array + 1; index < data->tokens[array].after && docs->frame_count < OCC_DOCS_SNAPSHOTS;
         index = data->tokens[index].after) {
        occ_doc_frame frame = {0};
        if (data->tokens[index].kind == DATA_JSON_OBJECT && parse_frame(&frame, data, index)) {
            docs->frames[docs->frame_count++] = frame;
        }
    }

    qsort(docs->frames, docs->frame_count, sizeof(*docs->frames), compare_frames);
}
