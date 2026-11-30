/*
 ** data_sync_win32.c - 5 functions.
 ** data_session_token - Reuse or persist an enrollment token.
 ** data_session_enroll - Enroll or recover the current installation.
 ** data_session_health - Read the service’s public readiness result.
 ** data_session_load_tasks - Commit and cache a complete task response.
 ** occupation_data_refresh - Refresh the profile, presence and task board.
 ** See also: data_session_win32.c, data_commands_win32.c.
 */
#include "data_win32.h"
#include "data_model.h"

#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static bool data_session_token(occupation_data* data) {
    if (*data->token) {
        return true;
    }
    if (!data_token_create(data->token)) {
        return false;
    }

    wchar_t name[80];
    swprintf(name, sizeof(name) / sizeof(*name), L"device-%ls.secret", data->scope);
    if (data_store_write(data->root, name, data->token)) {
        return true;
    }

    SecureZeroMemory(data->token, sizeof(data->token));

    return false;
}

static data_response data_session_enroll(occupation_data* data) {
    if (!data_session_token(data)) {
        return (data_response){0};
    }

    char* json = data_enrollment_json(data->token);
    if (!json) {
        return (data_response){0};
    }

    wchar_t bootstrap[256] = {0};
    if (data->default_origin) {
        DWORD length = GetEnvironmentVariableW(L"OCCUPATION_BOOTSTRAP_CODE", bootstrap,
            sizeof(bootstrap) / sizeof(*bootstrap));
        if (length >= sizeof(bootstrap) / sizeof(*bootstrap)) {
            SecureZeroMemory(bootstrap, sizeof(bootstrap));
        }
    }

    data_response response = data_http_request(&data->http, L"POST", L"enroll", json, NULL, bootstrap);
    SecureZeroMemory(bootstrap, sizeof(bootstrap));
    if (data->default_origin && (response.status == 200 || response.status == 201)) {
        SetEnvironmentVariableW(L"OCCUPATION_BOOTSTRAP_CODE", NULL);
    }

    SecureZeroMemory(json, strlen(json));
    free(json);

    return response;
}

static bool data_session_health(occupation_data* data) {
    data_response response = data_http_request(&data->http, L"GET", L"health", NULL, NULL, NULL);
    data_json doc;
    bool online = false;
    if (response.status == 200 && data_json_parse(&doc, response.body)) {
        (void)data_json_bool(&doc, data_json_field(&doc, 0, "online"), &online);
        data_json_free(&doc);
    }

    free(response.body);

    return online;
}

bool data_session_load_tasks(occupation_data* data) {
    data_response response = data_http_request(&data->http, L"GET", L"tasks", NULL, data->token, NULL);
    occupation_task_snapshot* board = response.status == 200 ? data_model_tasks_read(response.body) : NULL;
    if (board) {
        wchar_t name[80];
        if (data_session_task_key(&data->profile, name)) {
            (void)data_store_write(data->root, name, response.body);
        }

        data_model_tasks_destroy(data->tasks);
        data->tasks = board;
    }
    if (response.status == 401 || response.status == 403) {
        data->authenticated = false;
        data_model_tasks_destroy(data->tasks);
        data->tasks = NULL;
    }

    free(response.body);

    return board != NULL;
}

bool occupation_data_refresh(occupation_data* data, bool away) {
    if (!data) {
        return false;
    }

    data->authenticated = false;
    data->online = data_session_health(data);
    if (!data->online) {
        return false;
    }

    const char* presence = away ? "{\"afk\":true}" : "{\"afk\":false}";
    data_response response = {0};
    if (*data->token) {
        response = data_http_request(&data->http, L"POST", L"presence", presence, data->token, NULL);
    }
    if (!*data->token || response.status == 401) {
        free(response.body);
        response = data_session_enroll(data);
    }

    occupation_profile profile;
    bool readable = (response.status == 200 || response.status == 201) &&
        data_model_profile_read(response.body, &profile);
    if (readable) {
        data_session_adopt(data, &profile, response.body);
    }

    free(response.body);

    if (!readable || !profile.approved) {
        return readable;
    }

    bool loaded = data_session_load_tasks(data);
    (void)occupation_data_refresh_engage(data);

    return loaded;
}
