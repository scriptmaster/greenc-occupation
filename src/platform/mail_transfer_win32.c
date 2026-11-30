/*
 ** mail_transfer_win32.c - 4 functions.
 ** occ_mail_thread - Perform one mail operation outside the workspace UI thread.
 ** occ_mail_begin - Validate and copy the selected account and action to the worker.
 ** occ_mail_poll - Adopt completed results and redraw the owner.
 ** occ_mail_task_dispose - Join and erase any outstanding transfer job.
 ** See also: mail_private_win32.h, mail_protocol_win32.c.
 */
#include "mail_private_win32.h"

#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static DWORD WINAPI occ_mail_thread(LPVOID context) {
    occ_mail_job* job = context;
    job->success = occ_mail_run(job);

    return 0;
}

bool occ_mail_begin(occ_mail* mail, occ_mail_job_kind kind, u32 selected) {
    if (mail->fixture || mail->transfer || !mail->store.count) { return false; }
    if (kind == OCC_MAIL_UPLOAD && (!occ_mail_email_valid(mail->recipient) ||
        wcspbrk(mail->subject, L"\r\n") || !mail->body[0])) {
        wcscpy(mail->status, L"Enter a recipient and a message before sending.");
        return false;
    }

    occ_mail_job* job = calloc(1, sizeof(*job));
    if (!job) { return false; }

    job->kind = kind;
    job->selected = selected;
    job->account = mail->store.accounts[mail->store.active];
    if (kind == OCC_MAIL_UPLOAD) {
        wcscpy(job->recipient, mail->recipient);
        wcscpy(job->subject, mail->subject);
        wcscpy(job->body, mail->body);
    }

    mail->transfer = CreateThread(NULL, 0, occ_mail_thread, job, 0, NULL);
    if (!mail->transfer) {
        SecureZeroMemory(job, sizeof(*job));
        free(job);
        wcscpy(mail->status, L"Could not start the mail transfer.");
        return false;
    }

    mail->job = job;
    wcscpy(mail->status, kind == OCC_MAIL_UPLOAD ? L"Sending…" : L"Connecting…");

    return true;
}

void occ_mail_poll(occ_mail* mail, HWND owner) {
    if (!mail || !mail->transfer || WaitForSingleObject(mail->transfer, 0) != WAIT_OBJECT_0) { return; }

    occ_mail_job* job = mail->job;
    CloseHandle(mail->transfer);
    mail->transfer = NULL;
    mail->job = NULL;
    if (job->success) {
        if (job->kind == OCC_MAIL_LIST) {
            mail->count = job->count;
            memcpy(mail->messages, job->messages, sizeof(mail->messages));
            wcscpy(mail->status, job->count ? L"Select a listed message to open it." : L"No messages in the Inbox.");
        } else if (job->kind == OCC_MAIL_READ) {
            wcscpy(mail->status, L"Message downloaded.");
            occ_mail_prompt(owner, L"Message source", job->message, _countof(job->message), false, true, true);
        } else {
            SecureZeroMemory(mail->recipient, sizeof(mail->recipient));
            SecureZeroMemory(mail->subject, sizeof(mail->subject));
            SecureZeroMemory(mail->body, sizeof(mail->body));
            wcscpy(mail->status, L"Message accepted by the SMTP server.");
        }
    } else {
        wcscpy(mail->status, L"Mail transfer failed. Check the server, account credentials, and TLS settings.");
    }

    SecureZeroMemory(job, sizeof(*job));
    free(job);
    InvalidateRect(owner, NULL, FALSE);
}

void occ_mail_task_dispose(occ_mail* mail) {
    if (mail->transfer) {
        WaitForSingleObject(mail->transfer, INFINITE);
        CloseHandle(mail->transfer);
        mail->transfer = NULL;
    }
    if (mail->job) {
        SecureZeroMemory(mail->job, sizeof(*mail->job));
        free(mail->job);
        mail->job = NULL;
    }
}
