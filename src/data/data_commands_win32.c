/*
 ** data_commands_win32.c - 5 functions.
 ** data_task_status_valid - Recognize writable board lanes.
 ** occupation_data_set_task_status - Patch one task and reload the current board.
 ** occupation_data_online - Return the last service reachability result.
 ** occupation_data_profile - Borrow the currently available profile.
 ** occupation_data_tasks - Borrow the currently available board.
 ** See also: data_session_win32.c, data_sync_win32.c, occupation_data.h.
 */
#include "data_win32.h"
#include "data_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

bool data_task_status_valid(const char* status) {
    static const char* known[] = { "todo", "in_progress", "in_review", "closed", "deferred" };
    for (size_t i = 0; i < sizeof(known) / sizeof(*known); i++) {
        if (strcmp(status, known[i]) == 0) {
            return true;
        }
    }

    return false;
}

bool occupation_data_set_task_status(occupation_data* data, const char* id, const char* status) {
    if (!data || !data->online || !data->authenticated || !data->profile.approved ||
        !status || !data_task_status_valid(status)) {
        return false;
    }

    wchar_t route[71];
    if (!data_command_route(route, sizeof(route) / sizeof(*route), L"tasks/", id, L"")) {
        return false;
    }

    char json[32];
    snprintf(json, sizeof(json), "{\"status\":\"%s\"}", status);
    data_response response = data_command_send(data, L"PATCH", route, json);
    free(response.body);
    if (response.status != 200) {
        return false;
    }

    (void)data_session_load_tasks(data);

    return true;
}

bool occupation_data_online(const occupation_data* data) {
    return data && data->online;
}

const occupation_profile* occupation_data_profile(const occupation_data* data) {
    return data && *data->profile.id ? &data->profile : NULL;
}

const occupation_task_snapshot* occupation_data_tasks(const occupation_data* data) {
    return data ? data->tasks : NULL;
}
