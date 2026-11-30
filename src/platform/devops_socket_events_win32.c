/*
 ** devops_socket_events_win32.c - 3 functions.
 ** devops_socket_events_init - Make dedicated events for WinHTTP completions.
 ** devops_socket_events_close - Wait for the last callback before releasing events.
 ** devops_socket_notification - Copy completion data away from WinHTTP buffers.
 ** See also: devops_internal_win32.h, devops_socket_win32.c.
 */

#include "devops_internal_win32.h"

bool devops_socket_events_init(devops_socket_events* events) {
    *events = (devops_socket_events){0};
    events->read = CreateEventW(NULL, FALSE, FALSE, NULL);
    events->write = CreateEventW(NULL, FALSE, FALSE, NULL);
    events->closing = CreateEventW(NULL, TRUE, FALSE, NULL);

    return events->read && events->write && events->closing;
}

void devops_socket_events_close(devops_socket_events* events) {
    if (events->handle && WinHttpCloseHandle(events->handle) && events->callback_attached) {
        WaitForSingleObject(events->closing, INFINITE);
    }
    if (events->read) { CloseHandle(events->read); }
    if (events->write) { CloseHandle(events->write); }
    if (events->closing) { CloseHandle(events->closing); }
    *events = (devops_socket_events){0};
}

void CALLBACK devops_socket_notification(HINTERNET handle, DWORD_PTR context, DWORD status, void* value, DWORD length) {
    devops_socket_events* events = (devops_socket_events*)context;
    (void)handle;
    if (!events) {
        return;
    }

    switch (status) {
        case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
        case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
            InterlockedExchange(&events->result, (LONG)status);
            SetEvent(events->read);
            break;
        case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
            if (value && length >= sizeof(events->packet)) {
                events->packet = *(const WINHTTP_WEB_SOCKET_STATUS*)value;
            } else {
                InterlockedExchange(&events->result, -1);
            }
            SetEvent(events->read);
            break;
        case WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE:
            SetEvent(events->write);
            break;
        case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
            InterlockedExchange(&events->result, -1);
            SetEvent(events->read);
            SetEvent(events->write);
            break;
        case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
            SetEvent(events->closing);
            break;
    }
}
