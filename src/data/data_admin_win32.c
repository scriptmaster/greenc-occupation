/*
 ** data_admin_win32.c - 5 functions.
 ** data_admin_ready - Check for a currently authenticated approved administrator.
 ** occupation_data_refresh_admin - Load a complete role and device catalog.
 ** occupation_data_admin - Borrow the administrator catalog.
 ** data_admin_finish - Adopt profile changes and refresh the catalog after a write.
 ** occupation_data_save_role - Create or edit a custom workspace role.
 ** See also: data_admin_device_win32.c, data_admin_model.c.
 */
#include "data_win32.h"
#include "data_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool data_admin_ready(const occupation_data* data) {
    return data && data->authenticated && data->online && data->profile.approved && data->profile.administrator;
}

bool occupation_data_refresh_admin(occupation_data* data) {
    if (!data_admin_ready(data)) {
        return false;
    }

    data_response roles = data_command_send(data, L"GET", L"roles", NULL);
    data_response devices = {0};
    if (roles.status == 200) {
        devices = data_command_send(data, L"GET", L"devices", NULL);
    }

    occupation_admin_snapshot* catalog = roles.status == 200 && devices.status == 200
        ? data_model_admin_read(roles.body, devices.body) : NULL;
    if (catalog || roles.status == 403 || devices.status == 403) {
        data_model_admin_destroy(data->admin);
        data->admin = catalog;
    }

    free(roles.body);
    free(devices.body);

    return catalog != NULL;
}

const occupation_admin_snapshot* occupation_data_admin(const occupation_data* data) {
    return data_admin_ready(data) ? data->admin : NULL;
}

bool data_admin_finish(occupation_data* data, data_response response, DWORD expected) {
    free(response.body);
    if (response.status != expected) {
        return false;
    }

    data_response current = data_command_send(data, L"GET", L"me", NULL);
    occupation_profile profile;
    if (current.status == 200 && data_model_profile_read(current.body, &profile) &&
        strcmp(data->profile.id, profile.id) == 0) {
        data_session_adopt(data, &profile, current.body);
    }

    free(current.body);
    (void)occupation_data_refresh_admin(data);

    return true;
}

bool occupation_data_save_role(occupation_data* data, const char* id_or_null, const char* name,
    bool editor, bool devops, bool cloud) {
    if (!data_admin_ready(data) || !name || !*name || strlen(name) > 256) {
        return false;
    }

    wchar_t route[72] = L"roles";
    if (id_or_null && (!strcmp(id_or_null, "developer") ||
        !data_command_route(route, sizeof(route) / sizeof(*route), L"roles/", id_or_null, L""))) {
        return false;
    }

    char* label = data_json_quote(name);
    if (!label) {
        return false;
    }

    char payload[1650];
    snprintf(payload, sizeof(payload), "{\"name\":%s,\"permissions\":{\"editor\":%s,\"devOps\":%s,\"cloud\":%s}}",
        label, editor ? "true" : "false", devops ? "true" : "false", cloud ? "true" : "false");
    free(label);
    data_response response = data_command_send(data, id_or_null ? L"PATCH" : L"POST", route, payload);

    return data_admin_finish(data, response, id_or_null ? 200 : 201);
}
