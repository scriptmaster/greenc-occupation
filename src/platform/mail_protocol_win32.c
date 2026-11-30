/*
 ** mail_protocol_win32.c - 5 functions.
 ** occ_mail_config_value - Append one escaped Windows curl config value.
 ** occ_mail_config_build - Construct a TLS-only protocol transfer request.
 ** occ_mail_identifiers - Decode message numbers returned by the server.
 ** occ_mail_read_text - Convert bounded raw message source for viewing.
 ** occ_mail_run - Execute one listing, fetch or submission.
 ** See also: mail_curl_win32.h, mail_transfer_win32.c.
 */
#include "mail_curl_win32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static bool occ_mail_config_value(char* config, size_t cap, const char* name, const wchar_t* value) {
    size_t cursor = strlen(config), key_length = strlen(name);
    if (cursor + key_length + 5 >= cap) { return false; }

    char encoded[4096];
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, encoded,
        sizeof(encoded), NULL, NULL)) { return false; }

    memcpy(config + cursor, name, key_length);
    cursor += key_length;
    config[cursor++] = ' ';
    config[cursor++] = '=';
    config[cursor++] = ' ';
    config[cursor++] = '"';
    bool ok = true;
    for (const char* byte = encoded; *byte; ++byte) {
        if (cursor + 4 >= cap || (u8)*byte < 32) { ok = false; break; }
        if (*byte == '"' || *byte == '\\') { config[cursor++] = '\\'; }
        config[cursor++] = *byte;
    }
    SecureZeroMemory(encoded, sizeof(encoded));

    config[cursor++] = '"';
    config[cursor++] = '\n';
    config[cursor] = 0;
    return ok;
}

static bool occ_mail_config_build(occ_mail_job* job, char* config, size_t cap) {
    wcscpy(job->message, L"");
    strcpy(config, "silent\nnoproxy = \"*\"\nconnect-timeout = 7\nmax-time = 20\n"
        "ssl-reqd\nproto = \"=imaps,pop3s,smtp,smtps\"\n");
    wchar_t url[540], login[_countof(job->account.username) + _countof(job->account.password) + 1];
    const occ_mail_account* account = &job->account;
    if (job->kind == OCC_MAIL_UPLOAD) {
        swprintf(url, _countof(url), L"%ls://%ls:%u/", account->starttls ? L"smtp" : L"smtps",
            account->outgoing, account->outgoing_port);
    } else if (account->pop3) {
        swprintf(url, _countof(url), L"pop3s://%ls:%u/", account->incoming, account->incoming_port);
        if (job->kind == OCC_MAIL_READ) {
            size_t length = wcslen(url);
            swprintf(url + length, _countof(url) - length, L"%u", job->selected);
        }
    } else {
        swprintf(url, _countof(url), L"imaps://%ls:%u/INBOX", account->incoming, account->incoming_port);
        if (job->kind == OCC_MAIL_READ) {
            size_t length = wcslen(url);
            swprintf(url + length, _countof(url) - length, L";UID=%u", job->selected);
        }
    }

    swprintf(login, _countof(login), L"%ls:%ls", account->username, account->password);
    bool ok = occ_mail_config_value(config, cap, "url", url) &&
        occ_mail_config_value(config, cap, "user", login);
    SecureZeroMemory(login, sizeof(login));
    if (job->kind == OCC_MAIL_UPLOAD) {
        ok = ok && occ_mail_config_value(config, cap, "mail-from", account->sender) &&
            occ_mail_config_value(config, cap, "mail-rcpt", job->recipient) &&
            occ_mail_config_value(config, cap, "upload-file", L"-");
    } else if (job->kind == OCC_MAIL_LIST && !account->pop3) {
        ok = ok && occ_mail_config_value(config, cap, "request", L"UID SEARCH ALL");
    }

    return ok;
}

static void occ_mail_identifiers(occ_mail_job* job, const char* listing) {
    for (const char* line = listing; *line;) {
        const char* end = strchr(line, '\n');
        if (!end) { end = line + strlen(line); }

        const char* word = line;
        if (!job->account.pop3) {
            if ((size_t)(end - line) >= 9 && !_strnicmp(line, "* SEARCH ", 9)) {
                word += 9;
            } else if ((size_t)(end - line) >= 7 && !_strnicmp(line, "SEARCH ", 7)) {
                word += 7;
            } else {
                word = end;
            }
        }
        while (word < end) {
            while (word < end && (*word == ' ' || *word == '\t')) { ++word; }
            if (word == end || *word < '0' || *word > '9') { break; }

            u64 id = 0;
            while (word < end && *word >= '0' && *word <= '9') {
                if (id <= UINT32_MAX) { id = id * 10 + (u32)(*word - '0'); }
                ++word;
            }
            if (id && id <= UINT32_MAX && (word == end || *word == ' ' || *word == '\r')) {
                if (job->count == OCC_MAIL_MESSAGE_LIMIT) {
                    memmove(job->messages, job->messages + 1, (OCC_MAIL_MESSAGE_LIMIT - 1) * sizeof(u32));
                    --job->count;
                }
                job->messages[job->count++] = (u32)id;
            }
            if (job->account.pop3) { break; }
        }

        line = *end ? end + 1 : end;
    }
}

static void occ_mail_read_text(occ_mail_job* job, const char* source) {
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source, -1, job->message, _countof(job->message))) {
        MultiByteToWideChar(CP_ACP, 0, source, -1, job->message, _countof(job->message));
    }

    for (wchar_t* current = job->message; *current; ++current) {
        if ((*current < 32 && *current != L'\n' && *current != L'\r' && *current != L'\t') ||
            (*current >= 0x202a && *current <= 0x202e) || (*current >= 0x2066 && *current <= 0x2069)) {
            *current = 0xfffd;
        }
    }
}

bool occ_mail_run(occ_mail_job* job) {
    if (!occ_mail_account_valid(&job->account)) { return false; }
    if (job->kind == OCC_MAIL_UPLOAD && !occ_mail_email_valid(job->recipient)) { return false; }

    char config[8192];
    char* raw = calloc(OCC_MAIL_RESULT_LIMIT, 1);
    char* payload = job->kind == OCC_MAIL_UPLOAD ? occ_mail_message(job) : NULL;
    bool ok = raw && (job->kind != OCC_MAIL_UPLOAD || payload) &&
        occ_mail_config_build(job, config, sizeof(config)) &&
        occ_mail_curl(config, payload, raw, OCC_MAIL_RESULT_LIMIT);
    if (ok && job->kind == OCC_MAIL_LIST) { occ_mail_identifiers(job, raw); }
    if (ok && job->kind == OCC_MAIL_READ) { occ_mail_read_text(job, raw); }

    SecureZeroMemory(config, sizeof(config));
    if (raw) { SecureZeroMemory(raw, OCC_MAIL_RESULT_LIMIT); }
    if (payload) { SecureZeroMemory(payload, strlen(payload)); }
    free(payload);
    free(raw);
    return ok;
}
