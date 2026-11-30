/*
 ** mail_private_win32.h - 13 functions.
 ** Private account storage, dialogs, rendering and transfer coordination.
 ** See also: occupation_mail.h, mail_store_win32.c, mail_transfer_win32.c.
 */
#pragma once

#include "occupation_mail.h"

#define OCC_MAIL_ACCOUNT_LIMIT 8
#define OCC_MAIL_BODY_LIMIT 16384
#define OCC_MAIL_RESULT_LIMIT (128u * 1024u)
#define OCC_MAIL_MESSAGE_LIMIT 50

enum {
    OCC_MAIL_CHOOSE = OCC_MAIL_ACTION_FIRST, OCC_MAIL_ADD, OCC_MAIL_GMAIL, OCC_MAIL_TAB, OCC_MAIL_FIELD,
    OCC_MAIL_TLS, OCC_MAIL_SAVE, OCC_MAIL_REMOVE, OCC_MAIL_REFRESH, OCC_MAIL_OPEN_RESULT,
    OCC_MAIL_COMPOSE_FIELD, OCC_MAIL_SEND
};

typedef enum { OCC_MAIL_INBOX, OCC_MAIL_COMPOSE, OCC_MAIL_ACCOUNTS } occ_mail_page;
typedef enum { OCC_MAIL_LIST, OCC_MAIL_READ, OCC_MAIL_UPLOAD } occ_mail_job_kind;

typedef struct {
    wchar_t sender[255], username[255], password[512];
    wchar_t incoming[254], outgoing[254];
    u16 incoming_port, outgoing_port;
    u8 pop3, starttls;
} occ_mail_account;

typedef struct {
    u32 version, count, active, reserved;
    occ_mail_account accounts[OCC_MAIL_ACCOUNT_LIMIT];
} occ_mail_store;

typedef struct {
    occ_mail_job_kind kind;
    occ_mail_account account;
    wchar_t recipient[255], subject[255], body[OCC_MAIL_BODY_LIMIT];
    wchar_t message[OCC_MAIL_RESULT_LIMIT];
    u32 selected, messages[OCC_MAIL_MESSAGE_LIMIT];
    size_t count;
    bool success;
} occ_mail_job;

struct occ_mail {
    wchar_t root[MAX_PATH], path[MAX_PATH], status[180];
    occ_mail_store store;
    occ_mail_account draft;
    wchar_t recipient[255], subject[255], body[OCC_MAIL_BODY_LIMIT];
    u32 messages[OCC_MAIL_MESSAGE_LIMIT];
    size_t count;
    occ_mail_page page;
    size_t editing;
    bool fixture;
    HANDLE transfer;
    occ_mail_job* job;
};

void occ_mail_defaults(occ_mail_account* account);
bool occ_mail_account_valid(const occ_mail_account* account);
bool occ_mail_email_valid(const wchar_t* address);
bool occ_mail_store_commit(occ_mail* mail, const occ_mail_store* updated);
bool occ_mail_prompt(HWND owner, const wchar_t* label, wchar_t* value, size_t capacity,
    bool secret, bool multiline, bool readonly);
void occ_mail_draw_accounts(occ_canvas* canvas, const occ_mail* mail, i32 form_top);
void occ_mail_selector(occ_canvas* canvas, occ_rect area, const wchar_t* label, u32 action, size_t item);
void occ_mail_draw_messages(occ_canvas* canvas, const occ_mail* mail, i32 form_top);
void occ_mail_edit_account(HWND owner, occ_mail* mail, size_t field);
void occ_mail_edit_draft(HWND owner, occ_mail* mail, size_t field);
bool occ_mail_begin(occ_mail* mail, occ_mail_job_kind kind, u32 selected);
void occ_mail_task_dispose(occ_mail* mail);
bool occ_mail_run(occ_mail_job* job);
