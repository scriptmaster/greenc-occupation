/*
 ** data_edit_win32.c - 5 functions.
 ** data_command_route - Build a route containing one safe identifier segment.
 ** data_command_send - Submit a request using the current verified installation.
 ** data_task_payload - Serialize create or edit task fields.
 ** occupation_data_create_task - Create a task and refresh the board.
 ** occupation_data_edit_task - Save changes to an existing task and refresh the board.
 ** See also: data_win32.h, data_commands_win32.c, data_profile_win32.c.
 */
#include "data_win32.h"
#include "data_json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

bool data_command_route(wchar_t* route, size_t capacity, const wchar_t* prefix, const char* id, const wchar_t* suffix) {
    if (!id || !*id || strlen(id) > 64 ||
        strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-_") != strlen(id)) {
        return false;
    }

    wchar_t segment[65];
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, id, -1, segment, 65) != 0 &&
        swprintf(route, capacity, L"%ls%ls%ls", prefix, segment, suffix) >= 0;
}

data_response data_command_send(occupation_data* data, const wchar_t* method, const wchar_t* route, const char* json) {
    if (!data || !data->online || !data->authenticated) {
        return (data_response){0};
    }

    data_response response = data_http_request(&data->http, method, route, json, data->token, NULL);
    if (response.status == 401) {
        data->authenticated = false;
    }

    return response;
}

static char* data_task_payload(const char* title, const char* description, const char* status, bool backlog) {
    if (!title || !*title || strlen(title) > 800 || !description || strlen(description) > 32000 ||
        (status && !data_task_status_valid(status))) {
        return NULL;
    }

    char* name = data_json_quote(title);
    char* details = data_json_quote(description);
    char* payload = NULL;
    if (name && details) {
        size_t capacity = strlen(name) + strlen(details) + 96;
        payload = malloc(capacity);
        if (payload) {
            const char* assignment = backlog ? "true" : "false";
            if (status) {
                (void)snprintf(payload, capacity, "{\"title\":%s,\"description\":%s,\"status\":\"%s\",\"backlog\":%s}",
                    name, details, status, assignment);
            } else {
                (void)snprintf(payload, capacity, "{\"title\":%s,\"description\":%s,\"backlog\":%s}",
                    name, details, assignment);
            }
        }
    }

    free(name);
    free(details);

    return payload;
}

bool occupation_data_create_task(occupation_data* data, const char* title, const char* description, bool backlog) {
    if (!data || !data->profile.approved) {
        return false;
    }

    char* json = data_task_payload(title, description, NULL, backlog);
    if (!json) {
        return false;
    }

    data_response response = data_command_send(data, L"POST", L"tasks", json);
    free(json);
    free(response.body);
    if (response.status == 201) {
        (void)data_session_load_tasks(data);
    }

    return response.status == 201;
}

bool occupation_data_edit_task(occupation_data* data, const char* id, const char* title, const char* description,
    const char* status, bool backlog) {
    wchar_t route[71];
    if (!data || !data->profile.approved || !status ||
        !data_command_route(route, sizeof(route) / sizeof(*route), L"tasks/", id, L"")) {
        return false;
    }

    char* json = data_task_payload(title, description, status, backlog);
    if (!json) {
        return false;
    }

    data_response response = data_command_send(data, L"PATCH", route, json);
    free(json);
    free(response.body);
    if (response.status == 200) {
        (void)data_session_load_tasks(data);
    }

    return response.status == 200;
}
