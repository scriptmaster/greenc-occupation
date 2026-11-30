/*
 ** devops_transcript_win32.c - 4 functions.
 ** devops_shell_connected - Publish a connection or shutdown state.
 ** devops_shell_transcript - Store a bounded plain-text terminal transcript.
 ** occ_devops_shell_output - Copy untrusted terminal output for display.
 ** occ_devops_shell_status - Read the current connection state.
 ** See also: devops_internal_win32.h, devops_socket_win32.c.
 */

#include "devops_internal_win32.h"
#include <string.h>

void devops_shell_connected(occupation_devops_shell* shell, occupation_devops_state state) {
    EnterCriticalSection(&shell->gate);
    if (!shell->revoked) {
        shell->state = state;
    }
    LeaveCriticalSection(&shell->gate);
}

void devops_shell_transcript(occupation_devops_shell* shell, const u8* input, size_t length) {
    EnterCriticalSection(&shell->gate);
    if (shell->revoked) {
        LeaveCriticalSection(&shell->gate);
        return;
    }

    if (length > DEVOPS_TERMINAL_LIMIT) {
        input += length - DEVOPS_TERMINAL_LIMIT;
        length = DEVOPS_TERMINAL_LIMIT;
    }
    if (length > DEVOPS_TERMINAL_LIMIT - shell->transcript_length) {
        size_t remove = shell->transcript_length - (DEVOPS_TERMINAL_LIMIT - length);
        shell->transcript_length -= remove;
        memmove(shell->transcript, shell->transcript + remove, shell->transcript_length);
    }

    for (size_t i = 0; i < length; ++i) {
        u8 value = input[i];
        if (value >= 32 || value == '\r' || value == '\n' || value == '\t') {
            shell->transcript[shell->transcript_length++] = (char)value;
        }
    }
    shell->transcript[shell->transcript_length] = '\0';
    LeaveCriticalSection(&shell->gate);
}

size_t occ_devops_shell_output(occupation_devops_shell* shell, char* output, size_t capacity) {
    size_t length = 0;
    if (!output || !capacity) {
        return 0;
    }

    if (shell) {
        EnterCriticalSection(&shell->gate);
        length = shell->transcript_length < capacity - 1 ? shell->transcript_length : capacity - 1;
        memcpy(output, shell->transcript + shell->transcript_length - length, length);
        LeaveCriticalSection(&shell->gate);
    }
    output[length] = '\0';

    return length;
}

occupation_devops_state occ_devops_shell_status(occupation_devops_shell* shell) {
    occupation_devops_state state = OCC_DEVOPS_DISCONNECTED;
    if (shell) {
        EnterCriticalSection(&shell->gate);
        state = shell->state;
        LeaveCriticalSection(&shell->gate);
    }

    return state;
}
