/*
 ** data_profile_win32.c - 1 function.
 ** occupation_data_save_profile - Edit and cache the current server-confirmed profile.
 ** See also: data_win32.h, data_session_win32.c.
 */
#include "data_win32.h"
#include "data_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool occupation_data_save_profile(occupation_data* data, const char* display_name, const char* email) {
    if (!data || !display_name || !email || strlen(display_name) >= sizeof(data->profile.display_name) ||
        strlen(email) >= sizeof(data->profile.email)) {
        return false;
    }

    char* name = data_json_quote(display_name);
    char* address = data_json_quote(email);
    char* payload = NULL;
    if (name && address) {
        size_t capacity = strlen(name) + strlen(address) + 48;
        payload = malloc(capacity);
        if (payload) {
            (void)snprintf(payload, capacity, "{\"displayName\":%s,\"email\":%s}", name, address);
        }
    }

    free(name);
    free(address);
    if (!payload) {
        return false;
    }

    data_response response = data_command_send(data, L"PATCH", L"me", payload);
    free(payload);

    occupation_profile edited;
    bool saved = response.status == 200 && data_model_profile_read(response.body, &edited) &&
        strcmp(edited.id, data->profile.id) == 0;
    if (saved) {
        data_session_adopt(data, &edited, response.body);
    }

    free(response.body);

    return saved;
}
