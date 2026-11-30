/*
 ** native_docs_smoke.c - 5 functions.
 ** text_is - Compare a disk note to the expected Unicode text.
 ** edit_note - Set the native editor contents and route the change.
 ** check_notes - Exercise atomic save, a failed write, and reopening.
 ** check_timesheet - Open a synthetic DPAPI-protected historical record.
 ** wmain - Open a hidden synthetic test window in an isolated profile.
 ** See also: occupation_docs.h, docs_storage_win32.c.
 */
#include "docs_internal_win32.h"
#include <objbase.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static bool text_is(const wchar_t* path, const wchar_t* expected) {
    wchar_t* actual;
    bool found = occ_docs_read_text(path, &actual) && actual && wcscmp(actual, expected) == 0;
    free(actual);
    return found;
}

static bool edit_note(occ_docs* docs, const wchar_t* value) {
    return SetWindowTextW(docs->editor, value) && occ_docs_command(docs, docs->editor, EN_CHANGE);
}

static bool check_notes(occ_docs* docs) {
    const wchar_t* initial = L"Sprint handoff — 予約\r\nOne action.";
    const wchar_t* updated = L"Updated and saved";
    if (docs->day_count != 90 || !edit_note(docs, initial) || !occ_docs_save_pending(docs) ||
        !text_is(docs->page_path, initial)) {
        return false;
    }

    HANDLE lock = CreateFileW(docs->page_path, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (lock == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool retained = edit_note(docs, updated) && !occ_docs_save_pending(docs) &&
        docs->dirty && text_is(docs->page_path, initial);
    CloseHandle(lock);
    if (!retained || !occ_docs_save_pending(docs) || !text_is(docs->page_path, updated)) {
        return false;
    }
    if (!occ_docs_open_page(docs, OCC_DOC_EVENTS) || !edit_note(docs, L"Company meeting.") ||
        !occ_docs_open_page(docs, OCC_DOC_JOURNAL)) {
        return false;
    }

    wchar_t saved[64];
    return GetWindowTextW(docs->editor, saved, 64) > 0 && wcscmp(saved, updated) == 0 &&
        !docs->dirty && !docs->read_only;
}

static bool check_timesheet(occ_docs* docs) {
    char json[] = "{\"Date\":\"2026-11-20\",\"Starts\":[\"2026-11-20T09:00:00+05:30\","
        "\"2026-11-20T10:00:00+05:30\"],\"LastActivity\":\"2026-11-20T10:01:00+05:30\","
        "\"Frames\":[{\"Slot\":\"2026-11-20T09:00:00+05:30\",\"RecordedAt\":\"2026-11-20T09:00:00+05:30\","
        "\"Description\":\"Synthetic handoff outline.\"},{\"Slot\":\"2026-11-20T10:00:00+05:30\","
        "\"RecordedAt\":\"2026-11-20T10:01:00+05:30\",\"Description\":\"Synthetic second note.\"}]}";
    /* Encoded 3×2 RGB test pattern from the synthetic profile. */
    char jpeg[] =
        "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAUEBAUEAwUFBAUGBgUGCA4JCAcHCBEMDQoOFBEVFBMRExMWGB8bFhceFx"
        "MTGyUcHiAhIyMjFRomKSYiKR8iIyL/2wBDAQYGBggHCBAJCRAiFhMWIiIiIiIiIiIiIiIiIiIiIiIiIiIiIiIiIiIi"
        "IiIiIiIiIiIiIiIiIiIiIiIiIiIiIiL/wAARCAACAAMDASIAAhEBAxEB/8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAw"
        "QFBgcICQoL/8QAtRAAAgEDAwIEAwUFBAQAAAF9AQIDAAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkK"
        "FhcYGRolJicoKSo0NTY3ODk6Q0RFRkdISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmq"
        "KjpKWmp6ipqrKztLW2t7i5usLDxMXGx8jJytLT1NXW19jZ2uHi4+Tl5ufo6erx8vP09fb3+Pn6/8QAHwEAAwEBAQEB"
        "AQEBAQAAAAAAAAECAwQFBgcICQoL/8QAtREAAgECBAQDBAcFBAQAAQJ3AAECAxEEBSExBhJBUQdhcRMiMoEIFEKRob"
        "HBCSMzUvAVYnLRChYkNOEl8RcYGRomJygpKjU2Nzg5OkNERUZHSElKU1RVVldYWVpjZGVmZ2hpanN0dXZ3eHl6goOE"
        "hYaHiImKkpOUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPExcbHyMnK0tPU1dbX2Nna4uPk5ebn6Onq8vP09fb3+P"
        "n6/9oADAMBAAIRAxEAPwDz2iiiu08I/9k=";
    const wchar_t* names[] = {L"timesheet-2026-11-20.secret", L"timesheet-639307422000000000.image.secret"};
    DATA_BLOB inputs[] = {{(DWORD)sizeof(json) - 1, (BYTE*)json}, {(DWORD)sizeof(jpeg) - 1, (BYTE*)jpeg}};
    for (size_t index = 0; index < sizeof(inputs) / sizeof(*inputs); ++index) {
        DATA_BLOB protected = {0};
        if (!CryptProtectData(&inputs[index], NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &protected)) {
            return false;
        }
        wchar_t path[OCC_DOCS_PATH];
        i32 count = swprintf(path, OCC_DOCS_PATH, L"%ls\\%ls", docs->data_root, names[index]);
        bool saved = false;
        if (count > 0 && count < OCC_DOCS_PATH) {
            HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                saved = WriteFile(file, protected.pbData, protected.cbData, &written, NULL) && written == protected.cbData;
                CloseHandle(file);
            }
        }
        LocalFree(protected.pbData);
        if (!saved) {
            return false;
        }
    }

    docs->page_day = (SYSTEMTIME){.wYear = 2026, .wMonth = 11, .wDay = 20};
    bool shown = occ_docs_open_page(docs, OCC_DOC_TIMESHEET) && docs->has_timesheet &&
        *docs->resume && wcscmp(docs->last, L"OUT  —") != 0 &&
        wcscmp(docs->snapshot_description, L"Synthetic handoff outline.") == 0 &&
        docs->frame_count == 2 && docs->snapshot && docs->snapshot_width == 3 && docs->snapshot_height == 2;
    BITMAPINFO preview = {0};
    preview.bmiHeader.biSize = sizeof(preview.bmiHeader);
    preview.bmiHeader.biWidth = 3;
    preview.bmiHeader.biHeight = -3;
    preview.bmiHeader.biPlanes = 1;
    preview.bmiHeader.biBitCount = 32;
    void* pixels = NULL;
    HBITMAP target = CreateDIBSection(NULL, &preview, DIB_RGB_COLORS, &pixels, NULL, 0);
    HDC dc = CreateCompatibleDC(NULL);
    bool painted = false;
    if (shown && dc && target) {
        HGDIOBJ old = SelectObject(dc, target);
        occ_canvas probe = {.dc = dc, .colors = occ_colors(false)};
        painted = occ_docs_snapshot_subpixel(docs, &probe, OCC_RECT(0, 1, 3, 3));
        GdiFlush();
        const u8* colors = pixels;
        painted = painted && colors[0] > colors[12] && colors[12] == docs->snapshot_pixels[0];
        SelectObject(dc, old);
    }
    if (target) { DeleteObject(target); }
    if (dc) { DeleteDC(dc); }

    occ_docs_snapshot_select(docs, 1);
    if (!shown || !painted || docs->frame_selected != 1 || docs->snapshot ||
        wcscmp(docs->snapshot_description, L"Synthetic second note.") != 0) {
        return false;
    }

    SYSTEMTIME local = {.wYear = 2026, .wMonth = 11, .wDay = 20, .wHour = 23}, utc;
    FILETIME time;
    if (!TzSpecificLocalTimeToSystemTimeEx(NULL, &local, &utc) || !SystemTimeToFileTime(&utc, &time)) {
        return false;
    }

    ULARGE_INTEGER sample = {.LowPart = time.dwLowDateTime, .HighPart = time.dwHighDateTime};
    const u64 minute = UINT64_C(600000000);
    if (!occ_docs_commit_activity(docs, sample.QuadPart) ||
        !occ_docs_commit_activity(docs, sample.QuadPart + minute) ||
        !occ_docs_commit_activity(docs, sample.QuadPart + 4 * minute) ||
        !occ_docs_commit_activity(docs, sample.QuadPart - minute)) {
        return false;
    }

    wchar_t ledger_path[OCC_DOCS_PATH];
    swprintf(ledger_path, OCC_DOCS_PATH, L"%ls\\timesheet-2026-11-20.secret", docs->data_root);
    size_t size = 0, starts = 0;
    char* record = occ_docs_read_secret(ledger_path, OCC_DOCS_TEXT, &size);
    data_json parsed;
    bool valid = record && data_json_parse(&parsed, record);
    if (valid) {
        size_t samples = data_json_field(&parsed, 0, "Starts");
        if (samples != DATA_JSON_NONE && parsed.tokens[samples].kind == DATA_JSON_ARRAY) {
            for (size_t token = samples + 1; token < parsed.tokens[samples].after; token = parsed.tokens[token].after) {
                ++starts;
            }
        }

        data_json_free(&parsed);
    }

    free(record);
    occ_docs_timesheet_load(docs);
    return valid && starts == 4 && docs->frame_count == 2 && docs->snapshot &&
        wcscmp(docs->snapshot_description, L"Synthetic handoff outline.") == 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2 || !CreateDirectoryW(argv[1], NULL)) {
        fwprintf(stderr, L"Provide a new directory for isolated Docs test data.\n");
        return 2;
    }

    HWND window = CreateWindowExW(0, L"STATIC", L"Occupation Docs smoke", WS_OVERLAPPED,
                                  0, 0, 640, 480, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!window) {
        return 1;
    }

    HRESULT apartment = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    occ_docs* docs = SUCCEEDED(apartment) ? occ_docs_create(window, argv[1], false) : NULL;
    bool passed = docs && check_notes(docs) && check_timesheet(docs);
    occ_docs_destroy(docs);
    DestroyWindow(window);
    if (SUCCEEDED(apartment)) {
        CoUninitialize();
    }

    puts(passed ? "Native Docs smoke passed." : "Native Docs smoke failed.");
    return passed ? 0 : 1;
}
