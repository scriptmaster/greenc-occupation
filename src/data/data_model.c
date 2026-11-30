/*
 ** data_model.c - 5 functions.
 ** data_model_text - Decode one string field.
 ** data_model_copy_text - Validate a string length before assigning a profile field.
 ** data_model_permissions - Read independent permissions and support legacy grants.
 ** data_model_profile_token - Read a profile embedded in a JSON response.
 ** data_model_profile_read - Parse one complete profile.
 ** See also: data_model.h, data_tasks.c.
 */
#include "data_model.h"

#include <stdlib.h>
#include <string.h>

char* data_model_text(const data_json* doc, size_t object, const char* field) {
    return data_json_string(doc, data_json_field(doc, object, field));
}

static bool data_model_copy_text(const data_json* doc, size_t object, const char* field, char* output, size_t capacity) {
    char* text = data_model_text(doc, object, field);
    size_t length = text ? strlen(text) : capacity;
    if (length < capacity) {
        memcpy(output, text, length + 1);
    }

    free(text);

    return length < capacity;
}

static bool data_model_permissions(const data_json* doc, size_t object, occupation_profile* profile) {
    if (!profile->approved) {
        return true;
    }

    size_t permissions = data_json_field(doc, object, "permissions");
    if (permissions == DATA_JSON_NONE || doc->tokens[permissions].kind == DATA_JSON_NULL) {
        bool legacy = false;
        if (data_json_bool(doc, data_json_field(doc, object, "isDeveloper"), &legacy) && legacy) {
            profile->editor = profile->devops = profile->cloud = true;
        }

        return true;
    }

    return data_json_bool(doc, data_json_field(doc, permissions, "editor"), &profile->editor) &&
        data_json_bool(doc, data_json_field(doc, permissions, "devOps"), &profile->devops) &&
        data_json_bool(doc, data_json_field(doc, permissions, "cloud"), &profile->cloud);
}

bool data_model_profile_token(const data_json* doc, size_t object, occupation_profile* profile) {
    occupation_profile incoming = {0};
    bool valid = data_model_copy_text(doc, object, "id", incoming.id, sizeof(incoming.id)) &&
        data_model_copy_text(doc, object, "username", incoming.username, sizeof(incoming.username)) &&
        data_model_copy_text(doc, object, "displayName", incoming.display_name, sizeof(incoming.display_name)) &&
        data_model_copy_text(doc, object, "email", incoming.email, sizeof(incoming.email)) &&
        data_json_bool(doc, data_json_field(doc, object, "approved"), &incoming.approved) &&
        data_json_bool(doc, data_json_field(doc, object, "isAdmin"), &incoming.administrator) &&
        *incoming.id && *incoming.username && data_model_permissions(doc, object, &incoming);
    if (valid) {
        *profile = incoming;
    }

    return valid;
}

bool data_model_profile_read(const char* input, occupation_profile* profile) {
    data_json doc;
    if (!data_json_parse(&doc, input)) {
        return false;
    }

    bool valid = data_model_profile_token(&doc, 0, profile);
    data_json_free(&doc);

    return valid;
}
