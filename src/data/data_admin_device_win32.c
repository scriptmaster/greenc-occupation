/*
 ** data_admin_device_win32.c - 3 functions.
 ** occupation_data_set_device_roles - Replace all roles assigned to an installation.
 ** occupation_data_approve_device - Approve a waiting installation.
 ** occupation_data_rename_device - Assign a device's public username.
 ** See also: data_admin_win32.c, data_win32.h.
 */
#include "data_win32.h"
#include "data_json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool occupation_data_set_device_roles(occupation_data* data, const char* device_id,
    const char* const* role_ids, size_t count) {
    wchar_t route[80];
    if (!data_admin_ready(data) || (!role_ids && count != 0) || count > 1024 ||
        !data_command_route(route, sizeof(route) / sizeof(*route), L"devices/", device_id, L"/roles")) {
        return false;
    }

    char* payload = malloc(16 + count * 67);
    if (!payload) {
        return false;
    }

    const char* prefix = "{\"roleIds\":[";
    size_t used = strlen(prefix);
    memcpy(payload, prefix, used);

    for (size_t i = 0; i < count; i++) {
        const char* id = role_ids[i];
        if (!id || !*id || strlen(id) > 64 || strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-_") != strlen(id)) {
            free(payload);

            return false;
        }

        size_t length = strlen(id);
        if (i != 0) {
            payload[used++] = ',';
        }

        payload[used++] = '"';
        memcpy(payload + used, id, length);
        used += length;
        payload[used++] = '"';
    }

    memcpy(payload + used, "]}", 3);
    data_response response = data_command_send(data, L"PATCH", route, payload);
    free(payload);

    return data_admin_finish(data, response, 200);
}

bool occupation_data_approve_device(occupation_data* data, const char* id) {
    wchar_t route[82];
    if (!data_admin_ready(data) ||
        !data_command_route(route, sizeof(route) / sizeof(*route), L"devices/", id, L"/approve")) {
        return false;
    }

    return data_admin_finish(data, data_command_send(data, L"POST", route, NULL), 200);
}

bool occupation_data_rename_device(occupation_data* data, const char* id, const char* username) {
    wchar_t route[74];
    if (!data_admin_ready(data) || !username || strlen(username) > 48 ||
        !data_command_route(route, sizeof(route) / sizeof(*route), L"devices/", id, L"")) {
        return false;
    }

    char* name = data_json_quote(username);
    if (!name) {
        return false;
    }

    char payload[320];
    snprintf(payload, sizeof(payload), "{\"username\":%s}", name);
    free(name);

    return data_admin_finish(data, data_command_send(data, L"PATCH", route, payload), 200);
}
