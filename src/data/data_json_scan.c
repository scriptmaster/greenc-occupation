/*
 ** data_json_scan.c - 3 functions.
 ** data_json_digit - Test the ASCII range permitted by JSON numbers.
 ** data_json_string_end - Validate JSON string escapes and locate its final quote.
 ** data_json_number_end - Check JSON number syntax and return its end.
 ** See also: data_json.h, data_json_parse.c.
 */
#include "data_json.h"

#include <ctype.h>
#include <string.h>

static bool data_json_digit(char digit) {
    return digit >= '0' && digit <= '9';
}

const char* data_json_string_end(const char* at) {
    for (at++; *at && *at != '"'; at++) {
        if ((unsigned char)*at < ' ') {
            return NULL;
        }
        if (*at != '\\') {
            continue;
        }

        at++;
        if (!*at || !strchr("\"\\/bfnrtu", *at)) {
            return NULL;
        }
        if (*at == 'u') {
            for (size_t digit = 0; digit < 4; digit++) {
                at++;
                if (!isxdigit((unsigned char)*at)) {
                    return NULL;
                }
            }
        }
    }

    return *at == '"' ? at : NULL;
}

const char* data_json_number_end(const char* at) {
    if (*at == '-') {
        at++;
    }
    if (!data_json_digit(*at)) {
        return NULL;
    }

    if (*at == '0') {
        at++;
    } else {
        while (data_json_digit(*at)) {
            at++;
        }
    }
    if (*at == '.') {
        at++;
        if (!data_json_digit(*at)) {
            return NULL;
        }

        while (data_json_digit(*at)) {
            at++;
        }
    }
    if (*at == 'e' || *at == 'E') {
        at++;
        if (*at == '+' || *at == '-') {
            at++;
        }
        if (!data_json_digit(*at)) {
            return NULL;
        }

        while (data_json_digit(*at)) {
            at++;
        }
    }

    return at;
}
