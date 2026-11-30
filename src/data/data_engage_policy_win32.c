/*
 ** data_engage_policy_win32.c - 3 functions.
 ** data_engage_domain - Check a configured public DNS hostname.
 ** data_engage_host - Extract an HTTPS host without credentials or a non-default port.
 ** occupation_engage_allows - Evaluate one enabled channel's destination policy.
 ** See also: data_engage_win32.c, occupation_data.h.
 */
#include "data_win32.h"

#include <string.h>

bool data_engage_domain(const char* domain) {
    size_t length = domain ? strlen(domain) : 0;
    if (length == 0 || length > 253 || !strchr(domain, '.')) {
        return false;
    }

    const char* last = strrchr(domain, '.') + 1;
    if (!*last || strspn(domain, "0123456789.") == length || strcmp(last, "localhost") == 0 ||
        strcmp(last, "local") == 0 || strcmp(last, "internal") == 0 ||
        strcmp(last, "test") == 0 || strcmp(last, "invalid") == 0) {
        return false;
    }

    for (const char* label = domain; *label;) {
        size_t count = strcspn(label, ".");
        if (count == 0 || count > 63 || *label == '-' || label[count - 1] == '-' ||
            strspn(label, "abcdefghijklmnopqrstuvwxyz0123456789-") != count) {
            return false;
        }

        label += count + (label[count] == '.' ? 1 : 0);
    }

    return true;
}

static bool data_engage_host(const char* address, char host[254]) {
    if (!address || strlen(address) > 2048 || _strnicmp(address, "https://", 8) != 0 ||
        strpbrk(address, "\\\t\r\n ")) {
        return false;
    }

    const char* authority = address + 8;
    if (memchr(authority, '@', strcspn(authority, "/?#"))) {
        return false;
    }

    wchar_t wide[2049];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, address, -1, wide, sizeof(wide) / sizeof(*wide))) {
        return false;
    }

    URL_COMPONENTS url = {
        .dwStructSize = sizeof(url), .dwHostNameLength = (DWORD)-1,
        .dwUserNameLength = (DWORD)-1, .dwPasswordLength = (DWORD)-1
    };
    if (!WinHttpCrackUrl(wide, 0, 0, &url) || url.nScheme != INTERNET_SCHEME_HTTPS ||
        url.nPort != INTERNET_DEFAULT_HTTPS_PORT || url.dwUserNameLength != 0 || url.dwPasswordLength != 0 ||
        url.dwHostNameLength == 0 || url.dwHostNameLength > 253) {
        return false;
    }

    for (DWORD i = 0; i < url.dwHostNameLength; i++) {
        wchar_t letter = url.lpszHostName[i];
        if (letter >= L'A' && letter <= L'Z') {
            letter = letter - L'A' + L'a';
        }
        if (letter > 127) {
            return false;
        }

        host[i] = (char)letter;
    }

    host[url.dwHostNameLength] = '\0';

    return data_engage_domain(host);
}

bool occupation_engage_allows(const occupation_engage_channel* channel, const char* https_url) {
    char host[254];
    if (!channel || !channel->enabled || !channel->domains || !data_engage_host(https_url, host)) {
        return false;
    }

    size_t length = strlen(host);
    for (size_t i = 0; i < channel->domain_count; i++) {
        const char* domain = channel->domains[i];
        if (data_engage_domain(domain)) {
            size_t size = strlen(domain);
            if (length >= size && (length == size || host[length - size - 1] == '.') &&
                strcmp(host + length - size, domain) == 0) {
                return true;
            }
        }
    }

    return false;
}
