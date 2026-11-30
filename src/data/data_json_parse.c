/*
 ** data_json_parse.c - 5 functions.
 ** data_json_skip_space - Advance past JSON whitespace.
 ** data_json_add - Append a token within the parser’s allocation limit.
 ** data_json_value - Parse one bounded-depth value and its descendants.
 ** data_json_parse - Build a token tree over a complete JSON document.
 ** data_json_free - Release the token tree.
 ** See also: data_json.h, data_json_scan.c.
 */
#include "data_json.h"

#include <stdlib.h>
#include <string.h>

#define DATA_JSON_TOKEN_LIMIT (1024u * 1024u)
#define DATA_JSON_DEPTH_LIMIT 32u

static const char* data_json_skip_space(const char* at) {
    while (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n') {
        at++;
    }

    return at;
}

static size_t data_json_add(data_json* doc, const char* at) {
    if (doc->count == doc->capacity) {
        if (doc->capacity >= DATA_JSON_TOKEN_LIMIT) {
            return DATA_JSON_NONE;
        }

        size_t capacity = doc->capacity == 0 ? 128 : doc->capacity * 2;
        data_json_token* tokens = realloc(doc->tokens, capacity * sizeof(*tokens));
        if (!tokens) {
            return DATA_JSON_NONE;
        }

        doc->tokens = tokens;
        doc->capacity = capacity;
    }

    size_t index = doc->count++;
    doc->tokens[index] = (data_json_token){ .start = (size_t)(at - doc->text) };

    return index;
}

static const char* data_json_value(data_json* doc, const char* at, size_t depth) {
    if (depth > DATA_JSON_DEPTH_LIMIT) {
        return NULL;
    }

    at = data_json_skip_space(at);
    size_t index = data_json_add(doc, at);
    if (index == DATA_JSON_NONE) {
        return NULL;
    }

    char start = *at;
    if (start == '{' || start == '[') {
        char end = start == '{' ? '}' : ']';
        doc->tokens[index].kind = start == '{' ? DATA_JSON_OBJECT : DATA_JSON_ARRAY;
        at = data_json_skip_space(at + 1);
        if (*at != end) {
            for (;;) {
                if (start == '{') {
                    if (*at != '"' || !(at = data_json_value(doc, at, depth + 1))) {
                        return NULL;
                    }

                    at = data_json_skip_space(at);
                    if (*at++ != ':') {
                        return NULL;
                    }
                }

                at = data_json_value(doc, at, depth + 1);
                if (!at) {
                    return NULL;
                }

                at = data_json_skip_space(at);
                if (*at == end) {
                    break;
                }
                if (*at++ != ',') {
                    return NULL;
                }

                at = data_json_skip_space(at);
            }
        }

        at++;
    } else if (start == '"') {
        doc->tokens[index].kind = DATA_JSON_STRING;
        at = data_json_string_end(at);
        if (at) {
            at++;
        }
    } else if (strncmp(at, "true", 4) == 0) {
        doc->tokens[index].kind = DATA_JSON_TRUE;
        at += 4;
    } else if (strncmp(at, "false", 5) == 0) {
        doc->tokens[index].kind = DATA_JSON_FALSE;
        at += 5;
    } else if (strncmp(at, "null", 4) == 0) {
        doc->tokens[index].kind = DATA_JSON_NULL;
        at += 4;
    } else {
        doc->tokens[index].kind = DATA_JSON_NUMBER;
        at = data_json_number_end(at);
    }

    if (at) {
        doc->tokens[index].end = (size_t)(at - doc->text);
        doc->tokens[index].after = doc->count;
    }

    return at;
}

bool data_json_parse(data_json* doc, const char* json) {
    *doc = (data_json){ .text = json };
    if (json) {
        const char* end = data_json_value(doc, json, 0);
        if (end && *data_json_skip_space(end) == '\0') {
            return true;
        }
    }

    data_json_free(doc);

    return false;
}

void data_json_free(data_json* doc) {
    free(doc->tokens);
    *doc = (data_json){0};
}
