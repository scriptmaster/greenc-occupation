/*
 ** mail_account_actions_win32.c - 2 functions.
 ** occ_mail_edit_port - Read one valid TCP port without changing the old one on failure.
 ** occ_mail_edit_account - Open the selected account input.
 ** See also: mail_dialog_win32.c, mail_actions_win32.c.
 */
#include "mail_private_win32.h"

#include <wchar.h>

static void occ_mail_edit_port(HWND owner, const wchar_t* label, u16* port) {
    wchar_t value[6];
    swprintf(value, _countof(value), L"%u", *port);
    if (!occ_mail_prompt(owner, label, value, _countof(value), false, false, false)) { return; }

    u32 number = 0;
    for (const wchar_t* digit = value; *digit; ++digit) {
        if (*digit < L'0' || *digit > L'9') {
            number = 0;
            break;
        }

        number = number * 10 + (u32)(*digit - L'0');
    }

    if (number && number <= UINT16_MAX) {
        *port = (u16)number;
    } else {
        MessageBoxW(owner, L"Enter a port from 1 through 65535.", label, MB_OK | MB_ICONINFORMATION);
    }
}

void occ_mail_edit_account(HWND owner, occ_mail* mail, size_t field) {
    occ_mail_account* account = &mail->draft;
    switch (field) {
        case 0:
            occ_mail_prompt(owner, L"From email address", account->sender, _countof(account->sender),
                false, false, false);
            break;
        case 1:
            occ_mail_prompt(owner, L"Username", account->username, _countof(account->username),
                false, false, false);
            break;
        case 2:
            occ_mail_prompt(owner, L"Password or app password", account->password, _countof(account->password),
                true, false, false);
            break;
        case 3:
            account->pop3 = !account->pop3;
            if (account->incoming_port == 993 || account->incoming_port == 995) {
                account->incoming_port = account->pop3 ? 995 : 993;
            }
            break;
        case 4:
            occ_mail_prompt(owner, L"Incoming TLS hostname", account->incoming, _countof(account->incoming),
                false, false, false);
            break;
        case 5:
            occ_mail_edit_port(owner, L"Incoming TLS port", &account->incoming_port);
            break;
        case 6:
            occ_mail_prompt(owner, L"Outgoing SMTP hostname", account->outgoing, _countof(account->outgoing),
                false, false, false);
            break;
        case 7:
            occ_mail_edit_port(owner, L"Outgoing SMTP port", &account->outgoing_port);
            break;
    }
}
