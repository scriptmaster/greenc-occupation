/*
 ** devops_shell_win32.c - 5 functions.
 ** devops_shell_create - Start an origin-pinned transport worker.
 ** occ_devops_shell_start - Open only a server-listed and role-granted target.
 ** occ_devops_shell_send - Queue one explicit line of terminal input.
 ** occ_devops_shell_revalidate - Stop and erase a revoked terminal.
 ** occ_devops_shell_destroy - Join the worker and free sensitive state.
 ** See also: devops_internal_win32.h, devops_socket_win32.c.
 */

#include "devops_internal_win32.h"
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

occupation_devops_shell* devops_shell_create(const wchar_t* host, INTERNET_PORT port, bool secure,
        const char* target, const char* identity, const char* token) {
    occupation_devops_shell* shell;
    wchar_t id[49];
    if (!host || !port || !devops_target_id(target) || !identity || !*identity || strlen(identity) >= 65 ||
        !data_token_valid(token) ||
        (secure ? wcscmp(host, L"occupation.in.msheriff.com") != 0 || port != 443 : wcscmp(host, L"127.0.0.1") != 0)) {
        return NULL;
    }

    shell = calloc(1, sizeof(*shell));
    if (!shell) {
        return NULL;
    }
    if (!InitializeCriticalSectionEx(&shell->gate, 0, 0)) {
        free(shell);
        return NULL;
    }

    wcscpy(shell->host, host);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, target, -1, id, _countof(id));
    swprintf(shell->route, _countof(shell->route), L"/occupation/api/dev/shell/%ls", id);
    strcpy(shell->identity, identity);
    strcpy(shell->token, token);
    shell->port = port;
    shell->secure = secure;
    shell->stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    shell->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    shell->state = OCC_DEVOPS_CONNECTING;
    if (shell->stop && shell->wake) {
        shell->worker = CreateThread(NULL, 0, devops_shell_worker, shell, 0, NULL);
    }
    if (!shell->worker) {
        occ_devops_shell_destroy(shell);
        return NULL;
    }

    return shell;
}

occupation_devops_shell* occ_devops_shell_start(const occupation_data* data,
        const occupation_devops_resources* resources, size_t index) {
    if (!occ_devops_can_shell(data, NULL) || !resources || index >= resources->target_count ||
        index >= OCC_DEVOPS_TARGET_LIMIT) {
        return NULL;
    }

    return devops_shell_create(L"occupation.in.msheriff.com", 443, true, resources->targets[index].id,
        data->profile.id, data->token);
}

bool occ_devops_shell_send(occupation_devops_shell* shell, const char* line) {
    size_t length = line ? strnlen(line, DEVOPS_INPUT_LIMIT) : 0;
    bool accepted = false;
    if (!shell || !length || length >= DEVOPS_INPUT_LIMIT || strpbrk(line, "\r\n") ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, line, -1, NULL, 0)) {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        u8 value = (u8)line[i];
        if ((value < 32 && value != '\t') || value == 127) {
            return false;
        }
    }

    EnterCriticalSection(&shell->gate);
    if (!shell->revoked && shell->state == OCC_DEVOPS_CONNECTED && !shell->queued_length) {
        memcpy(shell->queued, line, length);
        shell->queued[length] = '\r';
        shell->queued_length = length + 1;
        accepted = true;
        SetEvent(shell->wake);
    }
    LeaveCriticalSection(&shell->gate);

    return accepted;
}

void occ_devops_shell_revalidate(occupation_devops_shell* shell, const occupation_data* data) {
    if (!shell || occ_devops_can_shell(data, shell->identity)) {
        return;
    }

    EnterCriticalSection(&shell->gate);
    shell->revoked = true;
    shell->state = OCC_DEVOPS_DISCONNECTED;
    SecureZeroMemory(shell->transcript, sizeof(shell->transcript));
    SecureZeroMemory(shell->queued, sizeof(shell->queued));
    shell->transcript_length = shell->queued_length = 0;
    SetEvent(shell->stop);
    LeaveCriticalSection(&shell->gate);
}

void occ_devops_shell_destroy(occupation_devops_shell* shell) {
    if (!shell) {
        return;
    }

    if (shell->stop) { SetEvent(shell->stop); }
    if (shell->worker) {
        WaitForSingleObject(shell->worker, INFINITE);
        CloseHandle(shell->worker);
    }
    if (shell->stop) { CloseHandle(shell->stop); }
    if (shell->wake) { CloseHandle(shell->wake); }
    DeleteCriticalSection(&shell->gate);
    SecureZeroMemory(shell, sizeof(*shell));
    free(shell);
}
