/*
 ** devops_internal_win32.h - 8 declarations.
 ** devops_target_id - Validate one configured shell identifier.
 ** devops_shell_create - Start a worker with a fixed production or test origin.
 ** devops_shell_worker - Run the asynchronous WinHTTP socket.
 ** devops_shell_connected - Publish successful negotiation.
 ** devops_shell_transcript - Append received bytes to the bounded output.
 ** devops_socket_events_init - Allocate completion and handle-lifetime events.
 ** devops_socket_events_close - Close an asynchronous handle and wait for its final callback.
 ** devops_socket_notification - Transfer WinHTTP completion data to the owner.
 ** See also: occupation_devops.h, devops_shell_win32.c, devops_socket_win32.c.
 */

#pragma once

#include "data_win32.h"
#include "occupation_devops.h"

#define DEVOPS_TERMINAL_LIMIT 65536u
#define DEVOPS_INPUT_LIMIT 4096u

struct occupation_devops_shell {
    CRITICAL_SECTION gate;
    HANDLE stop, wake, worker;
    wchar_t host[96];
    wchar_t route[96];
    INTERNET_PORT port;
    bool secure, revoked;
    char identity[65];
    char token[OCCUPATION_ACCESS_TOKEN_CAPACITY];
    char queued[DEVOPS_INPUT_LIMIT + 1];
    size_t queued_length;
    char transcript[DEVOPS_TERMINAL_LIMIT + 1];
    size_t transcript_length;
    occupation_devops_state state;
};

typedef struct devops_socket_events {
    HINTERNET handle;
    HANDLE read, write, closing;
    bool callback_attached;
    volatile LONG result;
    WINHTTP_WEB_SOCKET_STATUS packet;
} devops_socket_events;

bool devops_target_id(const char* id);
occupation_devops_shell* devops_shell_create(const wchar_t* host, INTERNET_PORT port, bool secure,
    const char* target, const char* identity, const char* token);
DWORD WINAPI devops_shell_worker(void* context);
void devops_shell_connected(occupation_devops_shell* shell, occupation_devops_state state);
void devops_shell_transcript(occupation_devops_shell* shell, const u8* input, size_t length);
bool devops_socket_events_init(devops_socket_events* events);
void devops_socket_events_close(devops_socket_events* events);
void CALLBACK devops_socket_notification(HINTERNET handle, DWORD_PTR context, DWORD status, void* value, DWORD length);
