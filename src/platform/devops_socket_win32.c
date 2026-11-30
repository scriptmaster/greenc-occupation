/*
 ** devops_socket_win32.c - 5 functions.
 ** devops_socket_wait - Wait for a handshake stage or local cancellation.
 ** devops_socket_upgrade - Negotiate a same-origin, bearer-authenticated socket.
 ** devops_socket_send - Submit bounded explicit input without blocking its caller.
 ** devops_socket_read - Run concurrent WebSocket send and receive completions.
 ** devops_shell_worker - Own WinHTTP handles for the lifetime of the shell.
 ** See also: devops_internal_win32.h, devops_socket_events_win32.c.
 */

#include "devops_internal_win32.h"
#include <string.h>
#include <wchar.h>

static bool devops_socket_wait(const occupation_devops_shell* shell, const devops_socket_events* request, DWORD expected) {
    HANDLE events[] = {shell->stop, request->read};

    return WaitForMultipleObjects(_countof(events), events, FALSE, 8000) == WAIT_OBJECT_0 + 1 &&
        request->result == (LONG)expected;
}

static bool devops_socket_upgrade(occupation_devops_shell* shell, HINTERNET server,
        devops_socket_events* request, devops_socket_events* socket) {
    DWORD flags = shell->secure ? WINHTTP_FLAG_SECURE : 0;
    DWORD blocked = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
    DWORD status = 0, length = sizeof(status);
    DWORD_PTR context = (DWORD_PTR)request;
    wchar_t authorization[90];
    bool started;
    request->handle = WinHttpOpenRequest(server, L"GET", shell->route, NULL, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request->handle ||
        !WinHttpSetOption(request->handle, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context)) ||
        !WinHttpSetOption(request->handle, WINHTTP_OPTION_DISABLE_FEATURE, &blocked, sizeof(blocked)) ||
        !WinHttpSetOption(request->handle, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0)) {
        return false;
    }

    if (WinHttpSetStatusCallback(request->handle, devops_socket_notification,
            WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES, 0) ==
        WINHTTP_INVALID_STATUS_CALLBACK) {
        return false;
    }

    request->callback_attached = true;
    swprintf(authorization, _countof(authorization), L"Authorization: Bearer %hs", shell->token);
    started = WinHttpAddRequestHeaders(request->handle, authorization, (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD);
    SecureZeroMemory(authorization, sizeof(authorization));
    SecureZeroMemory(shell->token, sizeof(shell->token));
    if (!started || (!WinHttpSendRequest(request->handle, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
            WINHTTP_NO_REQUEST_DATA, 0, 0, context) && GetLastError() != ERROR_IO_PENDING) ||
        !devops_socket_wait(shell, request, WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE)) {
        return false;
    }
    if ((!WinHttpReceiveResponse(request->handle, NULL) && GetLastError() != ERROR_IO_PENDING) ||
        !devops_socket_wait(shell, request, WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE) ||
        !WinHttpQueryHeaders(request->handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL,
            &status, &length, WINHTTP_NO_HEADER_INDEX) || status != 101) {
        return false;
    }

    socket->handle = WinHttpWebSocketCompleteUpgrade(request->handle, (DWORD_PTR)socket);
    socket->callback_attached = socket->handle != NULL;

    return socket->handle != NULL;
}

static bool devops_socket_send(occupation_devops_shell* shell, devops_socket_events* socket,
        char transmit[DEVOPS_INPUT_LIMIT + 1], bool* pending) {
    DWORD status = NO_ERROR;
    EnterCriticalSection(&shell->gate);
    if (!shell->revoked && !*pending && shell->queued_length) {
        size_t length = shell->queued_length;
        memcpy(transmit, shell->queued, length);
        SecureZeroMemory(shell->queued, length);
        shell->queued_length = 0;
        status = WinHttpWebSocketSend(socket->handle, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, transmit, (DWORD)length);
        *pending = status == NO_ERROR || status == ERROR_IO_PENDING;
    }
    LeaveCriticalSection(&shell->gate);

    return status == NO_ERROR || status == ERROR_IO_PENDING;
}

static bool devops_socket_read(occupation_devops_shell* shell, devops_socket_events* socket,
        char transmit[DEVOPS_INPUT_LIMIT + 1], u8 receive[8192]) {
    HANDLE signals[] = {shell->stop, shell->wake, socket->read, socket->write};
    bool reading = false, sending = false;
    for (;;) {
        DWORD selected, status;
        if (WaitForSingleObject(shell->stop, 0) == WAIT_OBJECT_0) {
            return true;
        }
        if (!reading) {
            status = WinHttpWebSocketReceive(socket->handle, receive, 8192, NULL, NULL);
            if (status != NO_ERROR && status != ERROR_IO_PENDING) {
                return false;
            }
            reading = true;
        }
        if (!devops_socket_send(shell, socket, transmit, &sending)) {
            return false;
        }

        selected = WaitForMultipleObjects(_countof(signals), signals, FALSE, INFINITE);
        if (selected == WAIT_OBJECT_0) {
            return true;
        }
        if (socket->result < 0 || selected == WAIT_FAILED) {
            return false;
        }
        if (selected == WAIT_OBJECT_0 + 2) {
            reading = false;
            if (socket->packet.eBufferType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
                return true;
            }
            if (socket->packet.dwBytesTransferred > 8192) {
                return false;
            }
            devops_shell_transcript(shell, receive, socket->packet.dwBytesTransferred);
        } else if (selected == WAIT_OBJECT_0 + 3) {
            SecureZeroMemory(transmit, DEVOPS_INPUT_LIMIT + 1);
            sending = false;
        }
    }
}

DWORD WINAPI devops_shell_worker(void* context) {
    occupation_devops_shell* shell = context;
    HINTERNET session = NULL, server = NULL;
    devops_socket_events request = {0}, socket = {0};
    char transmit[DEVOPS_INPUT_LIMIT + 1] = {0};
    u8 receive[8192];
    bool success = false;
    if (devops_socket_events_init(&request) && devops_socket_events_init(&socket)) {
        session = WinHttpOpen(L"Occupation Native", shell->secure ? WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY :
            WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
    }
    if (session && WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000)) {
        server = WinHttpConnect(session, shell->host, shell->port, 0);
    }
    if (server && devops_socket_upgrade(shell, server, &request, &socket)) {
        devops_socket_events_close(&request);
        devops_shell_connected(shell, OCC_DEVOPS_CONNECTED);
        success = devops_socket_read(shell, &socket, transmit, receive);
    }

    devops_socket_events_close(&socket);
    devops_socket_events_close(&request);
    if (server) { WinHttpCloseHandle(server); }
    if (session) { WinHttpCloseHandle(session); }
    SecureZeroMemory(transmit, sizeof(transmit));
    SecureZeroMemory(receive, sizeof(receive));
    SecureZeroMemory(shell->token, sizeof(shell->token));
    devops_shell_connected(shell, success ? OCC_DEVOPS_DISCONNECTED : OCC_DEVOPS_ERROR);

    return 0;
}
