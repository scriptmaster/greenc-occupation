/*
 ** mail_curl_win32.c - 5 functions.
 ** occ_mail_pipe_security - Restrict the config pipe to the current user.
 ** occ_mail_spawn - Start only the installed System32 curl executable.
 ** occ_mail_pipe_wait - Finish or cancel one pending pipe operation.
 ** occ_mail_send_config - Write credentials to the expected curl child over the pipe.
 ** occ_mail_curl - Transfer a message or mailbox listing with bounded resources.
 ** See also: mail_curl_win32.h, mail_protocol_win32.c.
 */
#include "mail_curl_win32.h"

#include <objbase.h>
#include <sddl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static PSECURITY_DESCRIPTOR occ_mail_pipe_security(void) {
    HANDLE token = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) { return NULL; }

    PSECURITY_DESCRIPTOR descriptor = NULL;
    _Alignas(TOKEN_USER) BYTE bytes[512];
    DWORD length = 0;
    if (GetTokenInformation(token, TokenUser, bytes, sizeof(bytes), &length)) {
        TOKEN_USER* identity = (TOKEN_USER*)bytes;
        wchar_t* sid = NULL;
        if (ConvertSidToStringSidW(identity->User.Sid, &sid)) {
            wchar_t access[256];
            if (swprintf(access, _countof(access), L"D:P(A;;GA;;;%ls)", sid) > 0) {
                ConvertStringSecurityDescriptorToSecurityDescriptorW(access, SDDL_REVISION_1, &descriptor, NULL);
            }
            LocalFree(sid);
        }
    }

    CloseHandle(token);
    return descriptor;
}

static bool occ_mail_spawn(const wchar_t* config_path, HANDLE input, HANDLE output, HANDLE ignored,
    PROCESS_INFORMATION* child) {
    wchar_t executable[MAX_PATH], command[MAX_PATH * 2 + 32];
    UINT count = GetSystemDirectoryW(executable, _countof(executable));
    if (!count || count + _countof(L"\\curl.exe") >= _countof(executable)) { return false; }

    wcscat(executable, L"\\curl.exe");
    if (swprintf(command, _countof(command), L"\"%ls\" --disable --config \"%ls\"", executable, config_path) <= 0) {
        return false;
    }

    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &bytes);
    LPPROC_THREAD_ATTRIBUTE_LIST attributes = bytes ? malloc(bytes) : NULL;
    if (!attributes) { return false; }
    bool initialized = InitializeProcThreadAttributeList(attributes, 1, 0, &bytes) != 0;
    HANDLE inherited[] = {input, output, ignored};
    bool ready = initialized && UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
        inherited, sizeof(inherited), NULL, NULL);
    STARTUPINFOEXW startup = {0};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = input;
    startup.StartupInfo.hStdOutput = output;
    startup.StartupInfo.hStdError = ignored;
    startup.lpAttributeList = attributes;
    bool started = ready && CreateProcessW(executable, command, NULL, NULL, TRUE,
        CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, NULL, NULL, &startup.StartupInfo, child);
    if (initialized) { DeleteProcThreadAttributeList(attributes); }
    free(attributes);

    return started;
}

static bool occ_mail_pipe_wait(HANDLE pipe, OVERLAPPED* io, bool finished, DWORD error, DWORD* amount) {
    if (finished) { return true; }
    if (error != ERROR_IO_PENDING) { return false; }
    if (WaitForSingleObject(io->hEvent, 6000) == WAIT_OBJECT_0) {
        return GetOverlappedResult(pipe, io, amount, FALSE) != 0;
    }

    CancelIoEx(pipe, io);
    GetOverlappedResult(pipe, io, amount, TRUE);
    return false;
}

static bool occ_mail_send_config(HANDLE pipe, DWORD child, const char* config) {
    OVERLAPPED io = {0};
    io.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!io.hEvent) { return false; }

    DWORD amount = 0;
    bool connected = ConnectNamedPipe(pipe, &io) != 0;
    DWORD error = connected ? ERROR_SUCCESS : GetLastError();
    bool ok = error == ERROR_PIPE_CONNECTED || occ_mail_pipe_wait(pipe, &io, connected, error, &amount);
    ULONG client = 0;
    ok = ok && GetNamedPipeClientProcessId(pipe, &client) && client == child;
    if (ok) {
        ResetEvent(io.hEvent);
        size_t count = strlen(config);
        bool ready = WriteFile(pipe, config, (DWORD)count, &amount, &io) != 0;
        error = ready ? ERROR_SUCCESS : GetLastError();
        ok = occ_mail_pipe_wait(pipe, &io, ready, error, &amount) && amount == count;
    }
    CloseHandle(io.hEvent);
    return ok;
}

bool occ_mail_curl(const char* config, const char* payload, char* output, size_t cap) {
    GUID guid;
    wchar_t suffix[40], config_path[100];
    if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(&guid, suffix, _countof(suffix)) ||
        swprintf(config_path, _countof(config_path), L"\\\\.\\pipe\\GreenC.Occupation.Mail.%ls", suffix) <= 0) {
        return false;
    }

    PSECURITY_DESCRIPTOR descriptor = occ_mail_pipe_security();
    if (!descriptor) { return false; }
    SECURITY_ATTRIBUTES config_access = {sizeof(config_access), descriptor, FALSE};
    HANDLE pipe = CreateNamedPipeW(config_path, PIPE_ACCESS_OUTBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE | FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, 8192, 0, 6000, &config_access);
    LocalFree(descriptor);
    if (pipe == INVALID_HANDLE_VALUE) { return false; }

    SECURITY_ATTRIBUTES inherit = {sizeof(inherit), NULL, TRUE};
    HANDLE input = NULL, input_write = NULL, read = NULL, write = NULL;
    HANDLE ignored = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    PROCESS_INFORMATION child = {0};
    bool started = ignored != INVALID_HANDLE_VALUE && CreatePipe(&input, &input_write, &inherit, 0) &&
        CreatePipe(&read, &write, &inherit, 0) &&
        SetHandleInformation(input_write, HANDLE_FLAG_INHERIT, 0) &&
        SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0) &&
        occ_mail_spawn(config_path, input, write, ignored, &child);
    if (input) { CloseHandle(input); }
    if (write) { CloseHandle(write); }
    if (ignored != INVALID_HANDLE_VALUE) { CloseHandle(ignored); }

    bool ok = started && occ_mail_send_config(pipe, child.dwProcessId, config);
    CloseHandle(pipe);
    if (ok && payload) {
        DWORD written = 0;
        DWORD wanted = (DWORD)strlen(payload);
        ok = WriteFile(input_write, payload, wanted, &written, NULL) && written == wanted;
    }
    if (input_write) { CloseHandle(input_write); }

    size_t count = 0;
    while (ok) {
        DWORD received = 0;
        if (count + 1 >= cap) { ok = false; break; }
        if (!ReadFile(read, output + count, (DWORD)(cap - count - 1), &received, NULL)) {
            ok = GetLastError() == ERROR_BROKEN_PIPE;
            break;
        }
        if (!received) { break; }
        count += received;
    }
    if (read) { CloseHandle(read); }
    if (started) {
        if (!ok || WaitForSingleObject(child.hProcess, 2000) != WAIT_OBJECT_0) {
            TerminateProcess(child.hProcess, 1);
            ok = false;
        }
        DWORD code = 1;
        ok = ok && GetExitCodeProcess(child.hProcess, &code) && code == 0;
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    }

    output[count] = 0;
    return ok;
}
