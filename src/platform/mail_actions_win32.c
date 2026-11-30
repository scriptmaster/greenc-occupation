/*
 ** mail_actions_win32.c - 5 functions.
 ** occ_mail_choose - Select one saved email account with a native menu.
 ** occ_mail_save - Commit a validated account draft.
 ** occ_mail_remove - Delete a confirmed account and its local secret.
 ** occ_mail_edit_draft - Edit one outgoing message field.
 ** occ_mail_action - Dispatch native Email pointer commands.
 ** See also: mail_private_win32.h, mail_store_win32.c, mail_transfer_win32.c.
 */
#include "mail_private_win32.h"

#include <wchar.h>
#include <string.h>

static void occ_mail_choose(HWND owner, occ_mail* mail, occ_rect bounds) {
    HMENU menu = CreatePopupMenu();
    if (!menu) { return; }

    for (size_t index = 0; index < mail->store.count; ++index) {
        wchar_t label[512];
        size_t dest = 0;
        for (const wchar_t* source = mail->store.accounts[index].sender; *source; ++source) {
            if (*source == L'&') { label[dest++] = L'&'; }
            label[dest++] = *source;
        }
        label[dest] = 0;
        AppendMenuW(menu, MF_STRING | (index == mail->store.active ? MF_CHECKED : MF_UNCHECKED),
            index + 1, label);
    }

    POINT place = {bounds.left, bounds.bottom};
    ClientToScreen(owner, &place);
    UINT picked = (UINT)TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        place.x, place.y, owner, NULL);
    DestroyMenu(menu);
    if (!picked || picked > mail->store.count) { return; }

    occ_mail_store next = mail->store;
    next.active = picked - 1;
    bool ok = occ_mail_store_commit(mail, &next);
    SecureZeroMemory(&next, sizeof(next));
    if (!ok) {
        wcscpy(mail->status, L"The selected account could not be saved.");
        return;
    }

    mail->editing = mail->store.active;
    mail->draft = mail->store.accounts[mail->editing];
    mail->count = 0;
    mail->page = OCC_MAIL_INBOX;
    wcscpy(mail->status, L"Refresh to connect to this account.");
}

static void occ_mail_save(occ_mail* mail) {
    if (!occ_mail_account_valid(&mail->draft)) {
        wcscpy(mail->status, L"Enter an email address, username, password, and valid incoming and outgoing TLS settings.");
        return;
    }

    occ_mail_store next = mail->store;
    size_t index = mail->editing;
    if (index >= next.count) {
        if (next.count >= OCC_MAIL_ACCOUNT_LIMIT) {
            SecureZeroMemory(&next, sizeof(next));
            return;
        }
        index = next.count++;
    }

    next.active = (u32)index;
    next.accounts[index] = mail->draft;
    bool ok = occ_mail_store_commit(mail, &next);
    SecureZeroMemory(&next, sizeof(next));
    if (!ok) {
        wcscpy(mail->status, L"The account could not be encrypted and saved.");
        return;
    }

    mail->editing = index;
    mail->count = 0;
    wcscpy(mail->status, L"Account saved for this Windows user.");
}

static void occ_mail_remove(HWND owner, occ_mail* mail) {
    if (mail->editing >= mail->store.count || MessageBoxW(owner, L"Remove this saved mail account from Occupation?",
        L"Remove account", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) { return; }

    occ_mail_store next = mail->store;
    size_t index = mail->editing;
    if (index + 1 < next.count) {
        memmove(&next.accounts[index], &next.accounts[index + 1],
            (next.count - index - 1) * sizeof(next.accounts[0]));
    }

    if (--next.count && index >= next.count) { index = next.count - 1; }
    next.active = next.count ? (u32)index : 0;
    SecureZeroMemory(&next.accounts[next.count], sizeof(next.accounts[0]));
    bool ok = occ_mail_store_commit(mail, &next);
    SecureZeroMemory(&next, sizeof(next));
    if (!ok) {
        wcscpy(mail->status, L"The account could not be removed.");
        return;
    }

    mail->editing = mail->store.count ? mail->store.active : SIZE_MAX;
    if (mail->store.count) {
        mail->draft = mail->store.accounts[mail->editing];
    } else {
        occ_mail_defaults(&mail->draft);
    }

    mail->count = 0;
    wcscpy(mail->status, L"Account removed.");
}

void occ_mail_edit_draft(HWND owner, occ_mail* mail, size_t field) {
    if (field == 0) {
        occ_mail_prompt(owner, L"To", mail->recipient, _countof(mail->recipient), false, false, false);
    } else if (field == 1) {
        occ_mail_prompt(owner, L"Subject", mail->subject, _countof(mail->subject), false, false, false);
    } else if (field == 2) {
        occ_mail_prompt(owner, L"Message", mail->body, _countof(mail->body), false, true, false);
    }
}

void occ_mail_action(occ_desktop* desktop, occ_mail* mail, occ_region action) {
    if (!mail || mail->fixture) { return; }
    HWND owner = desktop->window;
    if (action.action == OCC_MAIL_GMAIL) {
        occ_activate(desktop, (occ_region){{0}, OCC_ACTION_GMAIL, 0});
        return;
    }

    if (action.action == OCC_MAIL_TAB && action.item <= OCC_MAIL_ACCOUNTS) {
        mail->page = (occ_mail_page)action.item;
    } else if (!mail->transfer) {
        switch (action.action) {
            case OCC_MAIL_CHOOSE: occ_mail_choose(owner, mail, action.bounds); break;
            case OCC_MAIL_ADD:
                occ_mail_defaults(&mail->draft);
                mail->editing = SIZE_MAX;
                mail->page = OCC_MAIL_ACCOUNTS;
                wcscpy(mail->status, L"Enter the new account details, then save.");
                break;
            case OCC_MAIL_FIELD: occ_mail_edit_account(owner, mail, action.item); break;
            case OCC_MAIL_TLS:
                mail->draft.starttls = !mail->draft.starttls;
                if (mail->draft.outgoing_port == 465 || mail->draft.outgoing_port == 587) {
                    mail->draft.outgoing_port = mail->draft.starttls ? 587 : 465;
                }
                break;
            case OCC_MAIL_SAVE: occ_mail_save(mail); break;
            case OCC_MAIL_REMOVE: occ_mail_remove(owner, mail); break;
            case OCC_MAIL_COMPOSE_FIELD: occ_mail_edit_draft(owner, mail, action.item); break;
            case OCC_MAIL_REFRESH: occ_mail_begin(mail, OCC_MAIL_LIST, 0); break;
            case OCC_MAIL_OPEN_RESULT:
                if (action.item < mail->count) {
                    occ_mail_begin(mail, OCC_MAIL_READ, mail->messages[action.item]);
                }
                break;
            case OCC_MAIL_SEND: occ_mail_begin(mail, OCC_MAIL_UPLOAD, 0); break;
        }
    }

    InvalidateRect(owner, NULL, FALSE);
}
