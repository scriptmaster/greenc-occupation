/*
 ** data_json_fields.c - 4 functions.
 ** data_json_field - Find a named member within one object.
 ** data_json_array_count - Count immediate array members.
 ** data_json_size - Read a non-negative integer within the native size range.
 ** data_json_bool - Read a JSON true or false token.
 ** See also: data_json.h, data_json_parse.c.
 */
#include "data_json.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

size_t data_json_field(const data_json* doc, size_t object, const char* name) {
    if (object >= doc->count || doc->tokens[object].kind != DATA_JSON_OBJECT) {
        return DATA_JSON_NONE;
    }

    size_t length = strlen(name);
    size_t end = doc->tokens[object].after;
    for (size_t key = object + 1; key < end; key = doc->tokens[key + 1].after) {
        size_t start = doc->tokens[key].start + 1;
        size_t size = doc->tokens[key].end - start - 1;
        const char* raw = doc->text + start;
        if (size == length && memcmp(raw, name, length) == 0) {
            return key + 1;
        }
        if (memchr(raw, '\\', size)) {
            char* decoded = data_json_string(doc, key);
            bool match = decoded && strcmp(decoded, name) == 0;
            free(decoded);
            if (match) {
                return key + 1;
            }
        }
    }

    return DATA_JSON_NONE;
}

bool data_json_array_count(const data_json* doc, size_t array, size_t* count) {
    if (array >= doc->count || doc->tokens[array].kind != DATA_JSON_ARRAY) {
        return false;
    }

    size_t size = 0;
    for (size_t item = array + 1; item < doc->tokens[array].after; item = doc->tokens[item].after) {
        size++;
    }

    *count = size;

    return true;
}

bool data_json_size(const data_json* doc, size_t token, size_t* value) {
    if (token >= doc->count || doc->tokens[token].kind != DATA_JSON_NUMBER) {
        return false;
    }

    size_t result = 0;
    for (size_t i = doc->tokens[token].start; i < doc->tokens[token].end; i++) {
        char digit = doc->text[i];
        if (digit < '0' || digit > '9') {
            return false;
        }

        size_t amount = (size_t)(digit - '0');
        if (result > (SIZE_MAX - amount) / 10) {
            return false;
        }

        result = result * 10 + amount;
    }

    *value = result;

    return true;
}

bool data_json_bool(const data_json* doc, size_t token, bool* value) {
    if (token >= doc->count || (doc->tokens[token].kind != DATA_JSON_TRUE && doc->tokens[token].kind != DATA_JSON_FALSE)) {
        return false;
    }

    *value = doc->tokens[token].kind == DATA_JSON_TRUE;

    return true;
}
