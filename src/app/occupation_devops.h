/*
 ** occupation_devops.h - 10 declarations.
 ** occ_devops_load_resources - Retrieve authorized developer resources.
 ** occ_devops_parse_resources - Read only resources granted to this installation.
 ** occ_devops_can_shell - Require a current DevOps grant for the same installation.
 ** occ_devops_shell_start - Connect to a broker target using the current role.
 ** occ_devops_shell_send - Queue explicit line input from the user.
 ** occ_devops_shell_output - Copy the current UTF-8 terminal transcript.
 ** occ_devops_shell_status - Read the connection state without blocking.
 ** occ_devops_shell_revalidate - Close and erase the session after grant loss.
 ** occ_devops_shell_destroy - Stop the worker and release its connection.
 ** occ_devops_console - Show one modal plain-text terminal for an owned shell.
 ** See also: devops_resources_win32.c, occupation_data.h.
 */

#pragma once

#include "occupation_data.h"
#include <windows.h>
#include <wchar.h>

#define OCC_DEVOPS_TARGET_LIMIT 24u

typedef struct occupation_devops_target {
    char id[49];
    wchar_t label[161];
} occupation_devops_target;

typedef struct occupation_devops_resources {
    wchar_t azure_url[2049];
    occupation_devops_target targets[OCC_DEVOPS_TARGET_LIMIT];
    size_t target_count;
} occupation_devops_resources;

typedef struct occupation_devops_shell occupation_devops_shell;

typedef enum occupation_devops_state {
    OCC_DEVOPS_CONNECTING,
    OCC_DEVOPS_CONNECTED,
    OCC_DEVOPS_DISCONNECTED,
    OCC_DEVOPS_ERROR
} occupation_devops_state;

/* Call on the workspace client's owning worker thread. */
bool occ_devops_load_resources(occupation_data* data, occupation_devops_resources* resources);
bool occ_devops_parse_resources(const char* json, bool allow_cloud, bool allow_shell,
    occupation_devops_resources* resources);
bool occ_devops_can_shell(const occupation_data* data, const char* identity);
occupation_devops_shell* occ_devops_shell_start(const occupation_data* data,
    const occupation_devops_resources* resources, size_t index);
bool occ_devops_shell_send(occupation_devops_shell* shell, const char* line);
size_t occ_devops_shell_output(occupation_devops_shell* shell, char* output, size_t capacity);
occupation_devops_state occ_devops_shell_status(occupation_devops_shell* shell);
void occ_devops_shell_revalidate(occupation_devops_shell* shell, const occupation_data* data);
void occ_devops_shell_destroy(occupation_devops_shell* shell);
void occ_devops_console(HWND owner, occupation_devops_shell* shell);
