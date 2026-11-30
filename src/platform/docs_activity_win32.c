/*
 ** docs_activity_win32.c - 2 functions.
 ** normal_input_desktop - Keep attendance out of the secure desktop.
 ** occ_docs_record_attendance - Checkpoint the last input without collecting its contents.
 ** See also: occupation_docs.h, docs_activity_ledger_win32.c.
 */
#include "docs_internal_win32.h"
#include <wchar.h>

static bool normal_input_desktop(void) {
    HDESK input = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (!input) {
        return false;
    }

    wchar_t name[64];
    DWORD needed = 0;
    bool active = GetUserObjectInformationW(input, UOI_NAME, name, sizeof(name), &needed) &&
        _wcsicmp(name, L"Default") == 0;
    CloseDesktop(input);
    return active;
}

void occ_docs_record_attendance(occ_docs* docs) {
    if (!docs || docs->fixture || !normal_input_desktop()) {
        return;
    }

    LASTINPUTINFO input = {.cbSize = sizeof(input)};
    if (!GetLastInputInfo(&input) || (docs->attendance_recorded && input.dwTime == docs->attendance_input)) {
        return;
    }

    DWORD idle = GetTickCount() - input.dwTime;
    if (idle >= 120000) {
        return;
    }

    FILETIME utc;
    GetSystemTimeAsFileTime(&utc);
    ULARGE_INTEGER ticks = {.LowPart = utc.dwLowDateTime, .HighPart = utc.dwHighDateTime};
    u64 observed = ticks.QuadPart - (u64)idle * UINT64_C(10000);
    if (observed < docs->attendance_start) {
        observed = docs->attendance_start;
    }

    if (occ_docs_commit_activity(docs, observed)) {
        docs->attendance_input = input.dwTime;
        docs->attendance_recorded = true;
        if (docs->visible && docs->page == OCC_DOC_TIMESHEET && !docs->frame_count) {
            occ_docs_timesheet_load(docs);
            InvalidateRect(docs->owner, NULL, FALSE);
        }
    }
}
