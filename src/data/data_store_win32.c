/*
 ** data_store_win32.c - 5 functions.
 ** data_store_root - Resolve the existing Occupation profile directory.
 ** data_store_scope - Produce an upper-case SHA-256 prefix for cache names.
 ** data_store_path - Join a trusted cache filename to the storage directory.
 ** data_store_read - Read and unprotect a bounded UTF-8 cache value.
 ** data_store_write - Atomically commit one protected cache value.
 ** See also: data_win32.h, data_session_win32.c.
 */
#include "data_win32.h"

#include <bcrypt.h>
#include <shlobj.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wincrypt.h>

#define DATA_STORE_PATH_CAPACITY (DATA_ROOT_CAPACITY + 128u)

bool data_store_root(wchar_t root[DATA_ROOT_CAPACITY]) {
    DWORD length = GetEnvironmentVariableW(L"OCCUPATION_DATA_DIR", root, DATA_ROOT_CAPACITY);
    if (length >= DATA_ROOT_CAPACITY) {
        return false;
    }
    if (length != 0) {
        return true;
    }

    wchar_t folder[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, folder))) {
        return false;
    }

    return swprintf(root, DATA_ROOT_CAPACITY, L"%ls\\GreenC\\Occupation", folder) >= 0;
}

bool data_store_scope(const char* text, wchar_t* hex, size_t length) {
    u8 digest[32];
    DWORD size = sizeof(digest);
    size_t input_size = strlen(text);
    if (input_size > MAXDWORD || length > 2 * sizeof(digest) ||
        !CryptHashCertificate2(BCRYPT_SHA256_ALGORITHM, 0, NULL, (const BYTE*)text, (DWORD)input_size, digest, &size) ||
        size != sizeof(digest)) {
        return false;
    }

    const wchar_t* digits = L"0123456789ABCDEF";
    for (size_t i = 0; i < length; i++) {
        hex[i] = digits[(i % 2 == 0 ? digest[i / 2] >> 4 : digest[i / 2]) & 15];
    }

    hex[length] = L'\0';

    return true;
}

static bool data_store_path(wchar_t path[DATA_STORE_PATH_CAPACITY], const wchar_t* root, const wchar_t* name) {
    return !wcspbrk(name, L"\\/:") && swprintf(path, DATA_STORE_PATH_CAPACITY, L"%ls\\%ls", root, name) >= 0;
}

char* data_store_read(const wchar_t* root, const wchar_t* name) {
    wchar_t path[DATA_STORE_PATH_CAPACITY];
    if (!data_store_path(path, root, name)) {
        return NULL;
    }

    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return NULL;
    }

    LARGE_INTEGER size;
    DATA_BLOB protected = {0};
    DWORD read = 0;
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= DATA_RESPONSE_MAX + 4096u) {
        protected.cbData = (DWORD)size.QuadPart;
        protected.pbData = malloc(protected.cbData);
        if (protected.pbData && !ReadFile(file, protected.pbData, protected.cbData, &read, NULL)) {
            read = 0;
        }
    }

    CloseHandle(file);

    DATA_BLOB plaintext = {0};
    char* text = NULL;
    if (read != 0 && read == protected.cbData &&
        CryptUnprotectData(&protected, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &plaintext)) {
        if (plaintext.cbData <= DATA_RESPONSE_MAX && (plaintext.cbData == 0 ||
            !memchr(plaintext.pbData, '\0', plaintext.cbData))) {
            text = malloc((size_t)plaintext.cbData + 1);
            if (text) {
                if (plaintext.cbData != 0) {
                    memcpy(text, plaintext.pbData, plaintext.cbData);
                }

                text[plaintext.cbData] = '\0';
            }
        }

        SecureZeroMemory(plaintext.pbData, plaintext.cbData);
        LocalFree(plaintext.pbData);
    }

    free(protected.pbData);

    return text;
}

bool data_store_write(const wchar_t* root, const wchar_t* name, const char* plaintext) {
    wchar_t final[DATA_STORE_PATH_CAPACITY];
    wchar_t pending[DATA_STORE_PATH_CAPACITY];
    size_t length = strlen(plaintext);
    u32 nonce[2];
    if (length > DATA_RESPONSE_MAX || !data_store_path(final, root, name) ||
        BCryptGenRandom(NULL, (PUCHAR)nonce, sizeof(nonce), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0 ||
        swprintf(pending, DATA_STORE_PATH_CAPACITY, L"%ls\\occupation-%08x%08x.tmp", root, nonce[0], nonce[1]) < 0) {
        return false;
    }

    i32 directory = SHCreateDirectoryExW(NULL, root, NULL);
    if (directory != ERROR_SUCCESS && directory != ERROR_ALREADY_EXISTS && directory != ERROR_FILE_EXISTS) {
        return false;
    }

    DATA_BLOB input = { (DWORD)length, (BYTE*)plaintext };
    DATA_BLOB protected = {0};
    if (!CryptProtectData(&input, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &protected)) {
        return false;
    }

    HANDLE file = CreateFileW(pending, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    bool committed = false;
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        bool complete = WriteFile(file, protected.pbData, protected.cbData, &written, NULL) &&
            written == protected.cbData && FlushFileBuffers(file);
        CloseHandle(file);
        committed = complete && MoveFileExW(pending, final, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!committed) {
            DeleteFileW(pending);
        }
    }

    LocalFree(protected.pbData);

    return committed;
}
