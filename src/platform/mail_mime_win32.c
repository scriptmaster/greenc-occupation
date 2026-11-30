/*
 ** mail_mime_win32.c - 4 functions.
 ** occ_mail_utf8 - Convert a complete bounded mail field into UTF-8.
 ** occ_mail_base64 - Encode MIME content with optional line wrapping.
 ** occ_mail_subject - Encode UTF-8 subject words within MIME limits.
 ** occ_mail_message - Build a complete plain-text mail payload.
 ** See also: mail_curl_win32.h, mail_protocol_win32.c.
 */
#include "mail_curl_win32.h"

#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char* occ_mail_utf8(const wchar_t* value) {
    i32 size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, NULL, 0, NULL, NULL);
    char* bytes = size > 0 ? malloc((size_t)size) : NULL;
    if (bytes && !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, bytes, size, NULL, NULL)) {
        free(bytes);
        return NULL;
    }

    return bytes;
}

static char* occ_mail_base64(const char* input, size_t count, bool lines) {
    DWORD size = 0;
    DWORD flags = CRYPT_STRING_BASE64 | (lines ? 0 : CRYPT_STRING_NOCRLF);
    if (!CryptBinaryToStringA((const BYTE*)input, (DWORD)count, flags, NULL, &size)) { return NULL; }

    char* result = malloc(size);
    if (result && !CryptBinaryToStringA((const BYTE*)input, (DWORD)count, flags, result, &size)) {
        free(result);
        return NULL;
    }

    return result;
}

static bool occ_mail_subject(const char* subject, char* output, size_t cap) {
    size_t cursor = 0, remaining = strlen(subject);
    output[0] = 0;
    while (remaining) {
        size_t count = remaining > 39 ? 39 : remaining;
        while (count < remaining && ((u8)subject[count] & 0xc0) == 0x80) { --count; }

        char* word = occ_mail_base64(subject, count, false);
        if (!word) { return false; }
        i32 written = snprintf(output + cursor, cap - cursor, "%s=?UTF-8?B?%s?=", cursor ? "\r\n " : "", word);
        free(word);
        if (written < 0 || (size_t)written >= cap - cursor) { return false; }
        cursor += (size_t)written;
        subject += count;
        remaining -= count;
    }

    return true;
}

char* occ_mail_message(const occ_mail_job* job) {
    char* from = occ_mail_utf8(job->account.sender);
    char* to = occ_mail_utf8(job->recipient);
    char* subject = occ_mail_utf8(job->subject);
    char* body = occ_mail_utf8(job->body);
    char title[4096];
    char* encoded = body ? occ_mail_base64(body, strlen(body), true) : NULL;
    if (body) { SecureZeroMemory(body, strlen(body)); }
    free(body);
    char* message = NULL;
    if (from && to && subject && encoded && occ_mail_subject(subject, title, sizeof(title))) {
        size_t cap = strlen(encoded) + strlen(title) + strlen(from) + strlen(to) + 256;
        message = malloc(cap);
        if (message) {
            static const char* const days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
            static const char* const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
            SYSTEMTIME now;
            GetSystemTime(&now);
            i32 size = snprintf(message, cap, "From: <%s>\r\nTo: <%s>\r\nSubject: %s\r\n"
                "Date: %s, %02u %s %04u %02u:%02u:%02u +0000\r\n"
                "MIME-Version: 1.0\r\nContent-Type: text/plain; charset=UTF-8\r\n"
                "Content-Transfer-Encoding: base64\r\n\r\n%s\r\n",
                from, to, title, days[now.wDayOfWeek], now.wDay, months[now.wMonth - 1], now.wYear,
                now.wHour, now.wMinute, now.wSecond, encoded);
            if (size < 0 || (size_t)size >= cap) {
                SecureZeroMemory(message, cap);
                free(message);
                message = NULL;
            }
        }
    }

    if (encoded) { SecureZeroMemory(encoded, strlen(encoded)); }
    if (subject) { SecureZeroMemory(subject, strlen(subject)); }
    free(encoded);
    free(subject);
    free(from);
    free(to);
    SecureZeroMemory(title, sizeof(title));
    return message;
}
