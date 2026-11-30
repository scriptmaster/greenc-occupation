/*
 ** occupation_mail.h - 5 functions.
 ** occ_mail_create - Load saved native inboxes or supply fixture defaults.
 ** occ_mail_destroy - Release the mail view and any outstanding transfer.
 ** occ_mail_draw - Paint the active native Email view.
 ** occ_mail_action - Dispatch one Email control action.
 ** occ_mail_poll - Adopt any completed mail transfer on the UI thread.
 ** See also: mail_private_win32.h, mail_store_win32.c, mail_view_win32.c.
 */
#pragma once

#include "desktop_win32.h"

typedef struct occ_mail occ_mail;

#define OCC_MAIL_ACTION_FIRST 60
#define OCC_MAIL_ACTION_LAST 79

occ_mail* occ_mail_create(const wchar_t* root, bool fixture);
void occ_mail_destroy(occ_mail* mail);
void occ_mail_draw(occ_canvas* canvas, occ_mail* mail);
void occ_mail_action(occ_desktop* desktop, occ_mail* mail, occ_region action);
void occ_mail_poll(occ_mail* mail, HWND owner);
