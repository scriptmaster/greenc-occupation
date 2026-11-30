/*
 ** reminders_store_win32.c - 5 functions.
 ** occ_reminder_valid - Reject malformed saved rules.
 ** occ_reminders_load - Decrypt and validate the native schedule.
 ** occ_reminders_create - Load the schedule or supply disabled defaults.
 ** occ_reminders_save - Encrypt and atomically replace the schedule.
 ** occ_reminders_destroy - Release the owned reminder collection.
 ** See also: reminders_win32.h, reminders_view_win32.c.
 */
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "reminders_win32.h"
#include <wincrypt.h>

typedef struct {
    u32 version, count;
    occ_reminder rows[OCC_REMINDER_LIMIT];
} occ_reminder_file;

static bool occ_reminder_valid(const occ_reminder* rule) {
    const wchar_t* end = wmemchr(rule->target, L'\0', 2049);
    return rule->title[0] && wmemchr(rule->title, L'\0', 97) && end &&
        (!rule->target[0] || (!wcsncmp(rule->target, L"https://", 8) && end > rule->target + 8) ||
            (!wcsncmp(rule->target, L"http://", 7) && end > rule->target + 7)) &&
        rule->minutes >= 1 && rule->minutes <= 525600 && rule->enabled <= 1;
}

static bool occ_reminders_load(occ_reminders* reminders) {
    HANDLE file = CreateFileW(reminders->path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) { return false; }
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > 1024 * 1024) {
        CloseHandle(file);
        return false;
    }

    DATA_BLOB cipher = {(DWORD)size.QuadPart, malloc((size_t)size.QuadPart)};
    DWORD read = 0;
    bool loaded = cipher.pbData && ReadFile(file, cipher.pbData, cipher.cbData, &read, NULL) &&
        read == cipher.cbData;
    CloseHandle(file);
    DATA_BLOB plain = {0};
    loaded = loaded && CryptUnprotectData(&cipher, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &plain);
    free(cipher.pbData);
    bool valid = loaded && plain.cbData == sizeof(occ_reminder_file);
    if (valid) {
        const occ_reminder_file* data = (const occ_reminder_file*)plain.pbData;
        valid = data->version == 1 && data->count <= OCC_REMINDER_LIMIT;
        for (size_t i = 0; valid && i < data->count; ++i) {
            valid = occ_reminder_valid(&data->rows[i]);
        }

        if (valid) {
            reminders->count = data->count;
            memcpy(reminders->rows, data->rows, data->count * sizeof(*data->rows));
        }
    }

    if (plain.pbData) {
        SecureZeroMemory(plain.pbData, plain.cbData);
        LocalFree(plain.pbData);
    }

    return valid;
}

occ_reminders* occ_reminders_create(const wchar_t* root, bool fixture) {
    occ_reminders* reminders = calloc(1, sizeof(*reminders));
    if (!reminders) { return NULL; }
    if (!fixture && swprintf(reminders->path, MAX_PATH, L"%ls\\reminders-native.secret", root) >= 0) {
        if (occ_reminders_load(reminders)) { reminders->saved = true; return reminders; }
    }

    const wchar_t* names[] = {L"Check Naukri", L"Check email", L"Review upcoming meetings", L"Check important messages"};
    reminders->count = 4;
    for (size_t i = 0; i < 4; ++i) {
        wcscpy(reminders->rows[i].title, names[i]);
        reminders->rows[i].minutes = 60;
    }

    wcscpy(reminders->rows[0].target, L"https://www.naukri.com/");
    return reminders;
}

bool occ_reminders_save(occ_reminders* reminders) {
    if (!reminders || !reminders->path[0]) { return false; }

    occ_reminder_file* data = calloc(1, sizeof(*data));
    if (!data) { return false; }
    data->version = 1;
    data->count = (u32)reminders->count;
    memcpy(data->rows, reminders->rows, reminders->count * sizeof(*data->rows));
    DATA_BLOB plain = {sizeof(*data), (BYTE*)data};
    DATA_BLOB cipher = {0};
    bool ok = CryptProtectData(&plain, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &cipher);
    SecureZeroMemory(data, sizeof(*data));
    free(data);
    if (!ok) { return false; }

    wchar_t temp[MAX_PATH];
    ok = swprintf(temp, MAX_PATH, L"%ls.%lu.tmp", reminders->path, (unsigned long)GetCurrentProcessId()) >= 0;
    if (ok) {
        HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        DWORD written = 0;
        ok = file != INVALID_HANDLE_VALUE && WriteFile(file, cipher.pbData, cipher.cbData, &written, NULL) &&
            written == cipher.cbData && FlushFileBuffers(file);
        if (file != INVALID_HANDLE_VALUE) { CloseHandle(file); }
        ok = ok && MoveFileExW(temp, reminders->path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!ok) { DeleteFileW(temp); }
    }

    LocalFree(cipher.pbData);
    reminders->saved = ok;
    return ok;
}

void occ_reminders_destroy(occ_reminders* reminders) {
    free(reminders);
}
