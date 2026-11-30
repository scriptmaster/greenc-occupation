/*
 ** data_json.h - 10 functions.
 ** data_json_parse - Build a bounded token tree over borrowed JSON.
 ** data_json_free - Release the token tree.
 ** data_json_field - Find a named object member.
 ** data_json_array_count - Count immediate array members.
 ** data_json_string - Decode a JSON string into caller-owned UTF-8.
 ** data_json_size - Read an unsigned integer in the size_t range.
 ** data_json_bool - Read a boolean value.
 ** data_json_quote - Encode UTF-8 into a caller-owned JSON string.
 ** data_json_string_end - Locate a syntactically valid string's final quote.
 ** data_json_number_end - Locate the end of a syntactically valid number.
 ** See also: data_json_parse.c, data_json_string.c, data_json_scan.c, data_json_fields.c.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define DATA_JSON_NONE ((size_t)-1)

typedef enum {
    DATA_JSON_OBJECT,
    DATA_JSON_ARRAY,
    DATA_JSON_STRING,
    DATA_JSON_NUMBER,
    DATA_JSON_TRUE,
    DATA_JSON_FALSE,
    DATA_JSON_NULL
} data_json_kind;

typedef struct {
    data_json_kind kind;
    size_t start;
    size_t end;
    size_t after;
} data_json_token;

typedef struct {
    const char* text;
    data_json_token* tokens;
    size_t count;
    size_t capacity;
} data_json;

bool data_json_parse(data_json* doc, const char* json);
void data_json_free(data_json* doc);
size_t data_json_field(const data_json* doc, size_t object, const char* name);
bool data_json_array_count(const data_json* doc, size_t array, size_t* count);
char* data_json_string(const data_json* doc, size_t token);
bool data_json_size(const data_json* doc, size_t token, size_t* value);
bool data_json_bool(const data_json* doc, size_t token, bool* value);
char* data_json_quote(const char* text);
const char* data_json_string_end(const char* at);
const char* data_json_number_end(const char* at);
