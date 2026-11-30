/*
 ** data_http_win32.c - 5 functions.
 ** data_api_address - Read the default or configured absolute API address.
 ** data_http_open - Validate the origin and open a bounded workspace connection.
 ** data_http_close - Release the WinHTTP connection and session.
 ** data_http_body - Read an optional response up to the configured maximum.
 ** data_http_request - Send one JSON request without following redirects.
 ** See also: data_win32.h, data_session_win32.c.
 */
#include "data_win32.h"

#include <stdlib.h>
#include <string.h>
#include <wchar.h>

bool data_api_address(wchar_t address[DATA_ADDRESS_CAPACITY]) {
    DWORD length = GetEnvironmentVariableW(L"OCCUPATION_API_URL", address, DATA_ADDRESS_CAPACITY);
    if (length >= DATA_ADDRESS_CAPACITY - 1) {
        return false;
    }
    if (length == 0) {
        wcscpy(address, DATA_DEFAULT_API);

        return true;
    }

    while (length != 0 && address[length - 1] == L'/') {
        length--;
    }

    address[length++] = L'/';
    address[length] = L'\0';

    return true;
}

bool data_http_open(data_http* http, const wchar_t* address) {
    *http = (data_http){0};
    URL_COMPONENTS url = {
        .dwStructSize = sizeof(url), .dwSchemeLength = (DWORD)-1, .dwHostNameLength = (DWORD)-1,
        .dwUrlPathLength = (DWORD)-1, .dwExtraInfoLength = (DWORD)-1,
        .dwUserNameLength = (DWORD)-1, .dwPasswordLength = (DWORD)-1
    };
    if (!WinHttpCrackUrl(address, 0, 0, &url) || url.dwHostNameLength == 0 || url.dwHostNameLength > 255 ||
        url.dwUserNameLength != 0 || url.dwPasswordLength != 0 || url.dwExtraInfoLength != 0 ||
        url.dwUrlPathLength == 0 || url.dwUrlPathLength >= DATA_ADDRESS_CAPACITY) {
        return false;
    }

    wchar_t host[256] = {0};
    memcpy(host, url.lpszHostName, url.dwHostNameLength * sizeof(wchar_t));
    bool loopback = _wcsicmp(host, L"localhost") == 0 || wcscmp(host, L"127.0.0.1") == 0 ||
        wcscmp(host, L"[::1]") == 0 || wcscmp(host, L"::1") == 0;
    bool secure = url.nScheme == INTERNET_SCHEME_HTTPS;
    if (!secure && !(url.nScheme == INTERNET_SCHEME_HTTP && loopback)) {
        return false;
    }

    memcpy(http->prefix, url.lpszUrlPath, url.dwUrlPathLength * sizeof(wchar_t));
    if (http->prefix[0] != L'/' || http->prefix[url.dwUrlPathLength - 1] != L'/' ||
        wcsstr(http->prefix, L"..") || wcsstr(http->prefix, L"//") || wcsstr(http->prefix, L"\\")) {
        return false;
    }
    if (wcsspn(http->prefix, L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_-.") !=
        url.dwUrlPathLength) {
        return false;
    }

    http->secure = secure;
    http->session = WinHttpOpen(L"Occupation Native/1.0",
        loopback ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!http->session || !WinHttpSetTimeouts(http->session, 3000, 4000, 5000, 5000)) {
        data_http_close(http);

        return false;
    }

    http->connection = WinHttpConnect(http->session, host, url.nPort, 0);
    if (!http->connection) {
        data_http_close(http);
    }

    return http->connection != NULL;
}

void data_http_close(data_http* http) {
    if (http->connection) {
        WinHttpCloseHandle(http->connection);
    }
    if (http->session) {
        WinHttpCloseHandle(http->session);
    }

    *http = (data_http){0};
}

static char* data_http_body(HINTERNET request) {
    size_t count = 0;
    size_t capacity = 0;
    char* body = NULL;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available) || available > DATA_RESPONSE_MAX - count) {
            break;
        }

        size_t need = count + available + 1;
        if (need > capacity) {
            capacity = need < 4096 ? 4096 : need + need / 2;
            char* next = realloc(body, capacity);
            if (!next) {
                break;
            }

            body = next;
        }
        if (available == 0) {
            body[count] = '\0';

            return body;
        }

        DWORD read = 0;
        if (!WinHttpReadData(request, body + count, available, &read) || read == 0 ||
            memchr(body + count, '\0', read)) {
            break;
        }

        count += read;
    }

    free(body);

    return NULL;
}

data_response data_http_request(data_http* http, const wchar_t* method, const wchar_t* route, const char* json,
    const char* token, const wchar_t* bootstrap) {
    wchar_t path[DATA_ADDRESS_CAPACITY + 128];
    if (wcslen(route) >= 128 || swprintf(path, sizeof(path) / sizeof(*path), L"%ls%ls", http->prefix, route) < 0) {
        return (data_response){0};
    }

    HINTERNET request = WinHttpOpenRequest(http->connection, method, path, NULL, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, http->secure ? WINHTTP_FLAG_SECURE : 0);
    if (!request) {
        return (data_response){0};
    }

    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    DWORD logon = WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH;
    bool valid = WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)) &&
        WinHttpSetOption(request, WINHTTP_OPTION_AUTOLOGON_POLICY, &logon, sizeof(logon));
    if (valid && token) {
        wchar_t value[68] = L"Authorization: Bearer ";
        valid = data_token_valid(token) && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, token, -1,
            value + 22, (i32)(sizeof(value) / sizeof(*value) - 22)) != 0 &&
            WinHttpAddRequestHeaders(request, value, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
        SecureZeroMemory(value, sizeof(value));
    }
    if (valid && bootstrap && *bootstrap) {
        wchar_t value[286];
        valid = !wcspbrk(bootstrap, L"\r\n") &&
            swprintf(value, sizeof(value) / sizeof(*value), L"X-Occupation-Bootstrap: %ls", bootstrap) >= 0 &&
            WinHttpAddRequestHeaders(request, value, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
        SecureZeroMemory(value, sizeof(value));
    }

    data_response response = {0};
    DWORD status_size = sizeof(response.status);
    size_t length = json ? strlen(json) : 0;
    if (valid && length <= DATA_RESPONSE_MAX &&
        WinHttpSendRequest(request, json ? L"Content-Type: application/json" : WINHTTP_NO_ADDITIONAL_HEADERS,
            json ? (DWORD)-1 : 0, (void*)json, (DWORD)length, (DWORD)length, 0) &&
        WinHttpReceiveResponse(request, NULL) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &response.status, &status_size, WINHTTP_NO_HEADER_INDEX)) {
        response.body = data_http_body(request);
    }

    WinHttpCloseHandle(request);

    return response;
}
