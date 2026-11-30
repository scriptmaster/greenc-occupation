/*
 ** data_session_win32.c - 5 functions.
 ** data_session_restore - Load existing token, profile and cached task data.
 ** occupation_data_create - Resolve the API origin and restore its local workspace.
 ** occupation_data_destroy - Close the workspace and clear credentials.
 ** data_session_task_key - Derive the existing per-profile task-cache filename.
 ** data_session_adopt - Adopt a server-confirmed profile.
 ** See also: data_win32.h, data_sync_win32.c, occupation_data.h.
 */
#include "data_win32.h"
#include "data_model.h"

#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static void data_session_restore(occupation_data* data) {
    wchar_t name[80];
    swprintf(name, sizeof(name) / sizeof(*name), L"device-%ls.secret", data->scope);
    char* token = data_store_read(data->root, name);
    if (token) {
        if (data_token_valid(token)) {
            memcpy(data->token, token, sizeof(data->token));
        }

        SecureZeroMemory(token, strlen(token));
        free(token);
    }
    if (!*data->token) {
        return;
    }

    swprintf(name, sizeof(name) / sizeof(*name), L"profile-%ls.secret", data->scope);
    char* profile = data_store_read(data->root, name);
    if (profile) {
        (void)data_model_profile_read(profile, &data->profile);
        free(profile);
    }
    if (data->profile.approved && data_session_task_key(&data->profile, name)) {
        char* json = data_store_read(data->root, name);
        data->tasks = data_model_tasks_read(json);
        free(json);
    }
}

occupation_data* occupation_data_create(void) {
    occupation_data* data = calloc(1, sizeof(*data));
    if (!data) {
        return NULL;
    }

    wchar_t address[DATA_ADDRESS_CAPACITY];
    char encoded[DATA_ADDRESS_CAPACITY * 4];
    if (!data_api_address(address) || !data_store_root(data->root) ||
        !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, address, -1, encoded, sizeof(encoded), NULL, NULL) ||
        !data_store_scope(encoded, data->scope, sizeof(data->scope) / sizeof(*data->scope) - 1) ||
        !data_http_open(&data->http, address)) {
        occupation_data_destroy(data);

        return NULL;
    }

    data->default_origin = wcscmp(address, DATA_DEFAULT_API) == 0;
    data_session_restore(data);

    return data;
}

void occupation_data_destroy(occupation_data* data) {
    if (!data) {
        return;
    }

    data_http_close(&data->http);
    data_model_tasks_destroy(data->tasks);
    data_model_admin_destroy(data->admin);
    data_engage_destroy(data->engage);
    SecureZeroMemory(data, sizeof(*data));
    free(data);
}

bool data_session_task_key(const occupation_profile* profile, wchar_t key[80]) {
    wchar_t hash[65];
    return *profile->id && data_store_scope(profile->id, hash, 64) &&
        swprintf(key, 80, L"tasks-%ls.cache", hash) >= 0;
}

void data_session_adopt(occupation_data* data, const occupation_profile* profile, const char* raw) {
    if (!profile->administrator || !profile->approved || strcmp(profile->id, data->profile.id) != 0) {
        data_model_admin_destroy(data->admin);
        data->admin = NULL;
    }
    if (!profile->approved || strcmp(profile->id, data->profile.id) != 0) {
        data_model_tasks_destroy(data->tasks);
        data->tasks = NULL;
        data_engage_destroy(data->engage);
        data->engage = NULL;
    }

    if (memcmp(&data->profile, profile, sizeof(*profile)) != 0) {
        wchar_t name[80];
        swprintf(name, sizeof(name) / sizeof(*name), L"profile-%ls.secret", data->scope);
        (void)data_store_write(data->root, name, raw);
        data->profile = *profile;
    }

    data->authenticated = true;
}
