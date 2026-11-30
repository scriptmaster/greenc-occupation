/*
 ** data_calls_win32.c - 1 function.
 ** occupation_data_copy_call_token - Copy a verified installation token for Calls.
 ** See also: occupation_data.h, data_session_win32.c.
 */
#include "data_win32.h"

#include <string.h>

bool occupation_data_copy_call_token(const occupation_data* data, char token[OCCUPATION_ACCESS_TOKEN_CAPACITY]) {
    if (!token) {
        return false;
    }

    SecureZeroMemory(token, OCCUPATION_ACCESS_TOKEN_CAPACITY);
    if (!data || !data->online || !data->authenticated || !data->profile.approved ||
        !data_token_valid(data->token)) {
        return false;
    }

    memcpy(token, data->token, OCCUPATION_ACCESS_TOKEN_CAPACITY);

    return true;
}
