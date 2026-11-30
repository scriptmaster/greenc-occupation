/*
 ** mail_validation_win32.c - 4 functions.
 ** occ_mail_dns_valid - Accept a bounded DNS hostname without URL syntax.
 ** occ_mail_email_valid - Accept one envelope mailbox.
 ** occ_mail_account_valid - Validate persisted and edited accounts.
 ** occ_mail_defaults - Supply a new account's editable defaults.
 ** See also: mail_private_win32.h, mail_store_win32.c.
 */
#include "mail_private_win32.h"

#include <wchar.h>

static bool occ_mail_dns_valid(const wchar_t* host) {
    size_t label = 0;
    const wchar_t* current = host;
    for (; *current; ++current) {
        wchar_t ch = *current;
        bool letter = (ch >= L'A' && ch <= L'Z') || (ch >= L'a' && ch <= L'z');
        bool digit = ch >= L'0' && ch <= L'9';
        if (ch == L'.') {
            if (!label || current[-1] == L'-') { return false; }
            label = 0;
        } else {
            if ((!letter && !digit && ch != L'-') || (!label && ch == L'-') || ++label > 63) {
                return false;
            }
        }
    }

    return label && current[-1] != L'-';
}

bool occ_mail_email_valid(const wchar_t* address) {
    const wchar_t* separator = wcschr(address, L'@');
    if (!separator || separator == address || separator - address > 64 ||
        !occ_mail_dns_valid(separator + 1)) { return false; }

    for (const wchar_t* current = address; current < separator; ++current) {
        wchar_t ch = *current;
        bool letter = (ch >= L'A' && ch <= L'Z') || (ch >= L'a' && ch <= L'z');
        bool digit = ch >= L'0' && ch <= L'9';
        if (!letter && !digit && !wcschr(L".!#$%&'*+-/=?^_\x60{|}~", ch)) { return false; }
    }

    return address[0] != L'.' && separator[-1] != L'.' && !wcsstr(address, L"..");
}

bool occ_mail_account_valid(const occ_mail_account* account) {
    if (!wmemchr(account->sender, 0, _countof(account->sender)) ||
        !wmemchr(account->username, 0, _countof(account->username)) ||
        !wmemchr(account->password, 0, _countof(account->password)) ||
        !wmemchr(account->incoming, 0, _countof(account->incoming)) ||
        !wmemchr(account->outgoing, 0, _countof(account->outgoing))) { return false; }

    if (!occ_mail_email_valid(account->sender) || !account->username[0] || !account->password[0] ||
        !occ_mail_dns_valid(account->incoming) || !occ_mail_dns_valid(account->outgoing) ||
        !account->incoming_port || !account->outgoing_port || account->pop3 > 1 ||
        account->starttls > 1 || wcschr(account->username, L':')) { return false; }

    const wchar_t* credentials[] = {account->username, account->password};
    for (size_t i = 0; i < _countof(credentials); ++i) {
        for (const wchar_t* current = credentials[i]; *current; ++current) {
            if (*current < 32 || *current == 127) { return false; }
        }
    }

    return true;
}

void occ_mail_defaults(occ_mail_account* account) {
    SecureZeroMemory(account, sizeof(*account));
    wcscpy(account->incoming, L"mail.latlongapi.com");
    wcscpy(account->outgoing, L"mail.latlongapi.com");
    account->incoming_port = 993;
    account->outgoing_port = 465;
}
