/*
 ** native_mail_smoke_win32.c - 4 functions.
 ** occ_test_store - Check DPAPI account reopening and bounded validation.
 ** occ_test_send - Check config and MIME pipes against an isolated TLS fixture.
 ** occ_test_inbox - Exercise secure IMAP and POP3S mailbox requests.
 ** main - Run both checks and return their paired result.
 ** See also: native_mail_smoke.py, mail_store_win32.c, mail_curl_win32.c.
 */
#include "mail_curl_win32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static bool occ_test_store(const char* directory, occ_mail_account* account) {
    wchar_t root[MAX_PATH];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, directory, -1, root, MAX_PATH)) {
        return false;
    }

    occ_mail_defaults(account);
    wcscpy(account->sender, L"test@example.test");
    wcscpy(account->username, L"fixture-user");
    wcscpy(account->password, L"fixture-pass");
    bool valid = occ_mail_account_valid(account) && !occ_mail_email_valid(L"a\r\n@example.test");
    occ_mail* initial = occ_mail_create(root, false);
    if (!initial) { return false; }
    occ_mail_store store = {0};
    store.version = 1;
    store.count = 1;
    store.accounts[0] = *account;
    bool saved = valid && occ_mail_store_commit(initial, &store);
    SecureZeroMemory(&store, sizeof(store));
    occ_mail_destroy(initial);
    occ_mail* reopened = occ_mail_create(root, false);
    bool result = saved && reopened && reopened->store.count == 1 &&
        !wcscmp(reopened->store.accounts[0].password, account->password);
    occ_mail_destroy(reopened);

    return result;
}

static bool occ_test_send(const char* port, const char* ca, const occ_mail_account* account) {
    occ_mail_job* job = calloc(1, sizeof(*job));
    if (!job) { return false; }
    job->account = *account;
    wcscpy(job->recipient, L"recipient@example.test");
    wcscpy(job->subject, L"Fixture mail");
    wcscpy(job->body, L"Local-only fixture body.");
    char* payload = occ_mail_message(job);
    SecureZeroMemory(job, sizeof(*job));
    free(job);
    if (!payload) { return false; }

    char config[MAX_PATH * 4], response[256];
    i32 length = snprintf(config, sizeof(config),
        "silent\nnoproxy=\"*\"\nssl-reqd\nssl-no-revoke\nmax-time=8\n"
        "cacert=\"%s\"\nurl=\"smtps://127.0.0.1:%s/\"\nuser=\"fixture-user:fixture-pass\"\n"
        "mail-from=\"test@example.test\"\nmail-rcpt=\"recipient@example.test\"\nupload-file=\"-\"\n", ca, port);
    bool sent = length > 0 && (size_t)length < sizeof(config) &&
        occ_mail_curl(config, payload, response, sizeof(response));
    SecureZeroMemory(payload, strlen(payload));
    free(payload);

    return sent;
}

static bool occ_test_inbox(const char* port, const char* ca, bool pop3) {
    char config[MAX_PATH * 4], response[4096];
    i32 length = snprintf(config, sizeof(config),
        "silent\nnoproxy=\"*\"\nssl-reqd\nssl-no-revoke\nmax-time=8\n"
        "cacert=\"%s\"\nurl=\"%s://127.0.0.1:%s/%s\"\n"
        "user=\"fixture-user:fixture-pass\"\n%s",
        ca, pop3 ? "pop3s" : "imaps", port, pop3 ? "" : "INBOX",
        pop3 ? "" : "request=\"UID SEARCH ALL\"\n");
    bool received = length > 0 && (size_t)length < sizeof(config) &&
        occ_mail_curl(config, NULL, response, sizeof(response));
    return received && strstr(response, pop3 ? "1 88" : "101 104") != NULL;
}

int main(int argc, char** argv) {
    if (argc != 6) { return 2; }
    occ_mail_account account;
    bool stored = occ_test_store(argv[1], &account);
    bool sent = stored && occ_test_send(argv[2], argv[3], &account);
    bool pop3 = stored && occ_test_inbox(argv[4], argv[3], true);
    bool imap = stored && occ_test_inbox(argv[5], argv[3], false);
    SecureZeroMemory(&account, sizeof(account));
    printf("DPAPI: %s; SMTP: %s; POP3: %s; IMAP: %s\n", stored ? "pass" : "fail",
        sent ? "pass" : "fail", pop3 ? "pass" : "fail", imap ? "pass" : "fail");
    return sent && pop3 && imap ? 0 : 1;
}
