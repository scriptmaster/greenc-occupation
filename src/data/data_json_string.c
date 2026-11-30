/*
 ** data_json_string.c - 4 functions.
 ** data_json_hex - Decode the four hex digits in a validated Unicode escape.
 ** data_json_write_utf8 - Append one Unicode scalar value.
 ** data_json_string - Decode a JSON string to owned UTF-8.
 ** data_json_quote - Serialize UTF-8 to an owned JSON string.
 ** See also: data_json.h, data_json_scan.c.
 */
#include "data_json.h"
#include "sys/builtin/types_intrinsic.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static u32 data_json_hex(const char* text) {
    u32 value = 0;
    for (size_t i = 0; i < 4; i++) {
        char digit = (char)tolower((unsigned char)text[i]);
        value = (value << 4) | (u32)(digit <= '9' ? digit - '0' : digit - 'a' + 10);
    }

    return value;
}

static char* data_json_write_utf8(char* out, u32 value) {
    if (value < 0x80) {
        *out++ = (char)value;
    } else if (value < 0x800) {
        *out++ = (char)(0xc0u | (value >> 6));
        *out++ = (char)(0x80u | (value & 0x3fu));
    } else if (value < 0x10000) {
        *out++ = (char)(0xe0u | (value >> 12));
        *out++ = (char)(0x80u | ((value >> 6) & 0x3fu));
        *out++ = (char)(0x80u | (value & 0x3fu));
    } else {
        *out++ = (char)(0xf0u | (value >> 18));
        *out++ = (char)(0x80u | ((value >> 12) & 0x3fu));
        *out++ = (char)(0x80u | ((value >> 6) & 0x3fu));
        *out++ = (char)(0x80u | (value & 0x3fu));
    }

    return out;
}

char* data_json_string(const data_json* doc, size_t token) {
    if (token >= doc->count || doc->tokens[token].kind != DATA_JSON_STRING) {
        return NULL;
    }

    const data_json_token* value = &doc->tokens[token];
    const char* at = doc->text + value->start + 1;
    const char* end = doc->text + value->end - 1;
    char* decoded = malloc((size_t)(end - at) + 1);
    if (!decoded) {
        return NULL;
    }

    char* output = decoded;
    while (at < end) {
        char input = *at++;
        if (input != '\\') {
            *output++ = input;
            continue;
        }

        input = *at++;
        if (input == 'u') {
            u32 scalar = data_json_hex(at);
            at += 4;
            if (scalar >= 0xd800 && scalar <= 0xdbff && end - at >= 6 &&
                at[0] == '\\' && at[1] == 'u') {
                u32 low = data_json_hex(at + 2);
                if (low >= 0xdc00 && low <= 0xdfff) {
                    scalar = 0x10000 + ((scalar - 0xd800) << 10) + (low - 0xdc00);
                    at += 6;
                }
            }
            if (scalar == 0 || (scalar >= 0xd800 && scalar <= 0xdfff)) {
                free(decoded);

                return NULL;
            }

            output = data_json_write_utf8(output, scalar);
        } else {
            const char* escapes = "bfnrt";
            const char* escape = strchr(escapes, input);
            *output++ = escape ? "\b\f\n\r\t"[escape - escapes] : input;
        }
    }

    *output = '\0';

    return decoded;
}

char* data_json_quote(const char* text) {
    size_t length = strlen(text);
    if (length > (SIZE_MAX - 3) / 6) {
        return NULL;
    }

    char* quoted = malloc(length * 6 + 3);
    if (!quoted) {
        return NULL;
    }

    char* output = quoted;
    *output++ = '"';
    for (; *text; text++) {
        u8 byte = (u8)*text;
        if (*text == '\\' || *text == '"') {
            *output++ = '\\';
            *output++ = *text;
        } else if (byte < 0x20) {
            const char* hex = "0123456789abcdef";
            memcpy(output, "\\u00", 4);
            output += 4;
            *output++ = hex[byte >> 4];
            *output++ = hex[byte & 15];
        } else {
            *output++ = *text;
        }
    }

    *output++ = '"';
    *output = '\0';

    return quoted;
}
