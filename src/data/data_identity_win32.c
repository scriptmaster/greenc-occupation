/*
 ** data_identity_win32.c - 4 functions.
 ** data_token_valid - Require the server’s URL-safe, unpadded token shape.
 ** data_token_create - Generate the installation’s 32-byte token.
 ** data_identity_mac - Read an Ethernet or Wi-Fi adapter address.
 ** data_enrollment_json - Create the JSON payload for enrollment.
 ** See also: data_win32.h, data_session_win32.c.
 */
#include "data_win32.h"
#include "data_json.h"

#include <bcrypt.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wincrypt.h>

bool data_token_valid(const char* token) {
    const char* alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-";
    return token && strlen(token) == DATA_TOKEN_LENGTH && strspn(token, alphabet) == DATA_TOKEN_LENGTH &&
        strchr("AEIMQUYcgkosw048", token[DATA_TOKEN_LENGTH - 1]);
}

bool data_token_create(char token[DATA_TOKEN_LENGTH + 1]) {
    u8 random[32];
    char encoded[45] = {0};
    DWORD length = sizeof(encoded);
    bool created = BCryptGenRandom(NULL, random, sizeof(random), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0 &&
        CryptBinaryToStringA(random, sizeof(random), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, encoded, &length);
    SecureZeroMemory(random, sizeof(random));

    if (created) {
        for (size_t i = 0; i < DATA_TOKEN_LENGTH; i++) {
            token[i] = encoded[i] == '+' ? '-' : encoded[i] == '/' ? '_' : encoded[i];
        }

        token[DATA_TOKEN_LENGTH] = '\0';
    }

    SecureZeroMemory(encoded, sizeof(encoded));

    return created && data_token_valid(token);
}

static void data_identity_mac(char mac[13]) {
    ULONG size = 16u * 1024u;
    IP_ADAPTER_ADDRESSES* result = malloc(size);
    ULONG flags = GAA_FLAG_SKIP_UNICAST | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG status = result ? GetAdaptersAddresses(AF_UNSPEC, flags, NULL, result, &size) : ERROR_OUTOFMEMORY;
    if (status == ERROR_BUFFER_OVERFLOW && size <= 1024u * 1024u) {
        free(result);
        result = malloc(size);
        status = result ? GetAdaptersAddresses(AF_UNSPEC, flags, NULL, result, &size) : ERROR_OUTOFMEMORY;
    }

    IP_ADAPTER_ADDRESSES* chosen = NULL;
    if (status == ERROR_SUCCESS) {
        for (IP_ADAPTER_ADDRESSES* next = result; next; next = next->Next) {
            u8 zero[6] = {0};
            if ((next->IfType == IF_TYPE_ETHERNET_CSMACD || next->IfType == IF_TYPE_IEEE80211) &&
                next->PhysicalAddressLength == sizeof(zero) && memcmp(next->PhysicalAddress, zero, sizeof(zero)) &&
                (!chosen || (chosen->OperStatus != IfOperStatusUp && next->OperStatus == IfOperStatusUp))) {
                chosen = next;
            }
        }
    }

    if (chosen) {
        const char* digits = "0123456789ABCDEF";
        for (size_t i = 0; i < 6; i++) {
            u8 byte = chosen->PhysicalAddress[i];
            mac[2 * i] = digits[byte >> 4];
            mac[2 * i + 1] = digits[byte & 15];
        }
    }

    free(result);
}

char* data_enrollment_json(const char* token) {
    wchar_t computer[129];
    wchar_t user[129];
    DWORD computer_length = sizeof(computer) / sizeof(*computer);
    DWORD user_length = sizeof(user) / sizeof(*user);
    char computer_text[513];
    char user_text[513];
    if (!GetComputerNameW(computer, &computer_length) || !GetUserNameW(user, &user_length) ||
        !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, computer, -1, computer_text, sizeof(computer_text), NULL, NULL) ||
        !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, user, -1, user_text, sizeof(user_text), NULL, NULL)) {
        return NULL;
    }

    char mac[13] = {0};
    data_identity_mac(mac);
    char* name = data_json_quote(computer_text);
    char* username = data_json_quote(user_text);
    char* payload = NULL;
    if (name && username) {
        size_t capacity = strlen(name) + strlen(username) + DATA_TOKEN_LENGTH + 128;
        payload = malloc(capacity);
        if (payload) {
            (void)snprintf(payload, capacity, "{\"token\":\"%s\",\"deviceName\":%s,\"windowsUser\":%s,\"macAddress\":\"%s\"}",
                token, name, username, mac);
        }
    }

    free(name);
    free(username);

    return payload;
}
