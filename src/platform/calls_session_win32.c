/*
 ** calls_session_win32.c - 1 function.
 ** occ_calls_session_json - Serialize only a current identity for the production Calls origin.
 ** See also: calls_view_win32.c, data_json.h, occupation_data.h.
 */

#include "desktop_win32.h"
#include "data_json.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

bool occ_calls_session_json(const occ_desktop* state, wchar_t* output, size_t capacity) {
    static const wchar_t signed_out[] = L"{\"session\":null,\"resume\":null}";
    const occupation_profile* profile;
    char token[OCCUPATION_ACCESS_TOKEN_CAPACITY] = {0};
    char json[8192] = {0};
    if (!output || capacity < _countof(signed_out) || capacity > INT_MAX) {
        return false;
    }

    wmemcpy(output, signed_out, _countof(signed_out));
    /* The Calls configuration is pinned to production. Never export a fixture or
       override token even if that service marks the local device as approved. */
    if (!state || state->fixture || !state->snapshot ||
        GetEnvironmentVariableW(L"OCCUPATION_API_URL", NULL, 0) != 0) {
        return true;
    }

    profile = occupation_data_profile(state->snapshot);
    if (!profile || !profile->approved || !occupation_data_copy_call_token(state->snapshot, token)) {
        return true;
    }

    char* values[] = {
        data_json_quote(profile->id), data_json_quote(profile->username),
        data_json_quote(profile->display_name), data_json_quote(profile->email), data_json_quote(token)
    };
    SecureZeroMemory(token, sizeof(token));
    if (values[0] && values[1] && values[2] && values[3] && values[4]) {
        i32 length = snprintf(json, sizeof(json), "{\"session\":{\"id\":%s,\"username\":%s,\"displayName\":%s,"
            "\"email\":%s,\"isAdmin\":%s,\"accessToken\":%s},\"resume\":null}",
            values[0], values[1], values[2], values[3], profile->administrator ? "true" : "false", values[4]);
        if (length > 0 && (size_t)length < sizeof(json) &&
            !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, json, -1, output, (i32)capacity)) {
            wmemcpy(output, signed_out, _countof(signed_out));
        }
    }

    SecureZeroMemory(json, sizeof(json));
    for (size_t i = 0; i < _countof(values); ++i) {
        if (values[i]) {
            SecureZeroMemory(values[i], strlen(values[i]));
            free(values[i]);
        }
    }

    return true;
}
