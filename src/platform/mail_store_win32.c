/*
 ** mail_store_win32.c - 5 functions.
 ** occ_mail_read_store - Decrypt and validate a saved account collection.
 ** occ_mail_replace - Atomically replace a local encrypted account file.
 ** occ_mail_store_commit - Encrypt and atomically save a replacement collection.
 ** occ_mail_create - Load saved native inboxes or provide fixture defaults.
 ** occ_mail_destroy - Complete cleanup and erase local secrets.
 ** See also: mail_private_win32.h, mail_validation_win32.c.
 */
#include "mail_private_win32.h"
#include <wincrypt.h>

#include <stdlib.h>
#include <wchar.h>

static bool occ_mail_read_store(occ_mail* mail) {
    HANDLE file = CreateFileW(mail->path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) { return false; }

    BYTE encrypted[sizeof(occ_mail_store) + 4096];
    DWORD length = 0;
    LARGE_INTEGER total;
    bool ok = GetFileSizeEx(file, &total) && total.QuadPart > 0 && total.QuadPart < (i64)sizeof(encrypted) &&
        ReadFile(file, encrypted, sizeof(encrypted), &length, NULL) && length == (DWORD)total.QuadPart;
    CloseHandle(file);
    if (!ok) { return false; }

    DATA_BLOB input = {length, encrypted}, plain = {0};
    if (!CryptUnprotectData(&input, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &plain)) {
        return false;
    }

    const occ_mail_store* loaded = (const occ_mail_store*)plain.pbData;
    ok = plain.cbData == sizeof(*loaded) && loaded->version == 1 && loaded->count <= OCC_MAIL_ACCOUNT_LIMIT &&
        (!loaded->count || loaded->active < loaded->count);
    for (size_t i = 0; ok && i < loaded->count; ++i) {
        ok = occ_mail_account_valid(&loaded->accounts[i]);
    }
    if (ok) { mail->store = *loaded; }

    SecureZeroMemory(plain.pbData, plain.cbData);
    LocalFree(plain.pbData);
    return ok;
}

static bool occ_mail_replace(const occ_mail* mail, const DATA_BLOB* encrypted) {
    wchar_t temp[MAX_PATH];
    if (!GetTempFileNameW(mail->root, L"ocm", 0, temp)) { return false; }

    DWORD written = 0;
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    bool ok = file != INVALID_HANDLE_VALUE &&
        WriteFile(file, encrypted->pbData, encrypted->cbData, &written, NULL) &&
        written == encrypted->cbData && FlushFileBuffers(file);
    if (file != INVALID_HANDLE_VALUE) { CloseHandle(file); }
    if (ok) { ok = MoveFileExW(temp, mail->path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0; }
    if (!ok) { DeleteFileW(temp); }

    return ok;
}

bool occ_mail_store_commit(occ_mail* mail, const occ_mail_store* updated) {
    if (mail->fixture || !mail->path[0]) { return false; }

    DATA_BLOB input = {sizeof(*updated), (BYTE*)updated}, encrypted = {0};
    if (!CryptProtectData(&input, L"Occupation mail accounts", NULL, NULL, NULL,
        CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) { return false; }

    bool ok = occ_mail_replace(mail, &encrypted);
    LocalFree(encrypted.pbData);
    if (ok) { mail->store = *updated; }

    return ok;
}

occ_mail* occ_mail_create(const wchar_t* root, bool fixture) {
    occ_mail* mail = calloc(1, sizeof(*mail));
    if (!mail) { return NULL; }

    mail->fixture = fixture;
    mail->editing = SIZE_MAX;
    mail->store.version = 1;
    mail->page = OCC_MAIL_ACCOUNTS;
    occ_mail_defaults(&mail->draft);
    wcscpy(mail->status, L"Add a mail account. Verify the prefilled latlongapi.com settings with your mail administrator.");
    if (!fixture && root && wcslen(root) + _countof(L"\\native-mail.secret") < _countof(mail->path)) {
        wcscpy(mail->root, root);
        swprintf(mail->path, _countof(mail->path), L"%ls\\native-mail.secret", root);
        if (occ_mail_read_store(mail) && mail->store.count) {
            mail->editing = mail->store.active;
            mail->draft = mail->store.accounts[mail->editing];
            mail->page = OCC_MAIL_INBOX;
            wcscpy(mail->status, L"Refresh to connect to this account.");
        }
    }

    return mail;
}

void occ_mail_destroy(occ_mail* mail) {
    if (!mail) { return; }

    occ_mail_task_dispose(mail);
    SecureZeroMemory(mail, sizeof(*mail));
    free(mail);
}
