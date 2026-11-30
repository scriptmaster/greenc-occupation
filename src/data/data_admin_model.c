/*
 ** data_admin_model.c - 5 functions.
 ** data_admin_role_read - Parse the declared permissions of a role.
 ** data_admin_device_read - Parse an installation and all assigned role IDs.
 ** data_admin_rows - Allocate and fill the role and installation arrays.
 ** data_model_admin_read - Build a catalog from both service responses.
 ** data_model_admin_destroy - Release an owned catalog, including partial input.
 ** See also: data_model.h, data_admin_win32.c.
 */
#include "data_model.h"

#include <stdlib.h>

static bool data_admin_role_read(const data_json* doc, size_t object, occupation_role* role) {
    role->id = data_model_text(doc, object, "id");
    role->name = data_model_text(doc, object, "name");
    size_t permissions = data_json_field(doc, object, "permissions");

    return role->id && *role->id && role->name && *role->name &&
        data_json_bool(doc, data_json_field(doc, object, "builtIn"), &role->built_in) &&
        data_json_bool(doc, data_json_field(doc, permissions, "editor"), &role->editor) &&
        data_json_bool(doc, data_json_field(doc, permissions, "devOps"), &role->devops) &&
        data_json_bool(doc, data_json_field(doc, permissions, "cloud"), &role->cloud);
}

static bool data_admin_device_read(const data_json* doc, size_t object, occupation_device* device) {
    if (!data_model_profile_token(doc, object, &device->profile)) {
        return false;
    }

    size_t roles = data_json_field(doc, object, "roleIds");
    if (roles == DATA_JSON_NONE || doc->tokens[roles].kind == DATA_JSON_NULL) {
        return true;
    }
    if (!data_json_array_count(doc, roles, &device->role_count)) {
        return false;
    }

    const char** ids = calloc(device->role_count, sizeof(*ids));
    device->role_ids = ids;
    if (!ids && device->role_count != 0) {
        return false;
    }

    for (size_t item = roles + 1, i = 0; i < device->role_count; i++, item = doc->tokens[item].after) {
        ids[i] = data_json_string(doc, item);
        if (!ids[i] || !*ids[i]) {
            return false;
        }
    }

    return true;
}

static bool data_admin_rows(occupation_admin_snapshot* admin, const data_json* roles, const data_json* devices) {
    if (!data_json_array_count(roles, 0, &admin->role_count) ||
        !data_json_array_count(devices, 0, &admin->device_count)) {
        return false;
    }

    occupation_role* role_rows = calloc(admin->role_count, sizeof(*role_rows));
    occupation_device* device_rows = calloc(admin->device_count, sizeof(*device_rows));
    admin->roles = role_rows;
    admin->devices = device_rows;
    if ((!role_rows && admin->role_count != 0) || (!device_rows && admin->device_count != 0)) {
        return false;
    }

    for (size_t item = 1, i = 0; i < admin->role_count; i++, item = roles->tokens[item].after) {
        if (!data_admin_role_read(roles, item, &role_rows[i])) {
            return false;
        }
    }
    for (size_t item = 1, i = 0; i < admin->device_count; i++, item = devices->tokens[item].after) {
        if (!data_admin_device_read(devices, item, &device_rows[i])) {
            return false;
        }
    }

    return true;
}

occupation_admin_snapshot* data_model_admin_read(const char* role_json, const char* device_json) {
    data_json roles;
    data_json devices = {0};
    occupation_admin_snapshot* admin = NULL;
    if (data_json_parse(&roles, role_json) && data_json_parse(&devices, device_json)) {
        admin = calloc(1, sizeof(*admin));
        if (admin && !data_admin_rows(admin, &roles, &devices)) {
            data_model_admin_destroy(admin);
            admin = NULL;
        }
    }

    data_json_free(&roles);
    data_json_free(&devices);

    return admin;
}

void data_model_admin_destroy(occupation_admin_snapshot* catalog) {
    if (!catalog) {
        return;
    }

    if (catalog->roles) {
        for (size_t i = 0; i < catalog->role_count; i++) {
            free((void*)catalog->roles[i].id);
            free((void*)catalog->roles[i].name);
        }
    }
    if (catalog->devices) {
        for (size_t i = 0; i < catalog->device_count; i++) {
            const occupation_device* device = &catalog->devices[i];
            if (device->role_ids) {
                for (size_t role = 0; role < device->role_count; role++) {
                    free((void*)device->role_ids[role]);
                }
            }

            free((void*)device->role_ids);
        }
    }

    free((void*)catalog->roles);
    free((void*)catalog->devices);
    free(catalog);
}
