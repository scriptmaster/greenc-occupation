/*
 ** data_win32.h - 21 functions.
 ** data_http_open - Initialize an origin-scoped WinHTTP workspace connection.
 ** data_http_close - Release WinHTTP handles.
 ** data_http_request - Send one bounded request using explicit credentials.
 ** data_api_address - Choose the default or configured API address.
 ** data_store_root - Resolve the Occupation cache directory.
 ** data_store_scope - Hash the API address for cache interoperability.
 ** data_store_read - Load one protected UTF-8 value.
 ** data_store_write - Protect and atomically replace one UTF-8 value.
 ** data_token_valid - Check the shape of an enrollment token.
 ** data_token_create - Generate a cryptographically random enrollment token.
 ** data_enrollment_json - Encode the local installation details for enrollment.
 ** data_session_adopt - Refresh the profile’s cache and invalidate unsafe board data.
 ** data_session_task_key - Derive the active profile's cache filename.
 ** data_session_load_tasks - Refresh the writable board from the server.
 ** data_task_status_valid - Recognize writable status codes.
 ** data_command_route - Build an entity path with a validated ID.
 ** data_command_send - Submit an authenticated mutation and observe permission loss.
 ** data_admin_ready - Require an online, approved administrator.
 ** data_admin_finish - Consume a mutation result and refresh the role catalog.
 ** data_engage_destroy - Release the stored channel policy.
 ** data_engage_domain - Check one configured public DNS hostname.
 ** See also: data_http_win32.c, data_store_win32.c, data_identity_win32.c.
 */
#pragma once

#include "occupation_data.h"
#include "sys/builtin/types_intrinsic.h"

#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>

#define DATA_ROOT_CAPACITY 1024u
#define DATA_ADDRESS_CAPACITY 1024u
#define DATA_RESPONSE_MAX (16u * 1024u * 1024u)
#define DATA_TOKEN_LENGTH (OCCUPATION_ACCESS_TOKEN_CAPACITY - 1u)
#define DATA_DEFAULT_API L"https://occupation.in.msheriff.com/occupation/api/"

typedef struct {
    HINTERNET session;
    HINTERNET connection;
    wchar_t prefix[DATA_ADDRESS_CAPACITY];
    bool secure;
} data_http;

typedef struct {
    DWORD status;
    char* body;
} data_response;

struct occupation_data {
    data_http http;
    wchar_t root[DATA_ROOT_CAPACITY];
    wchar_t scope[17];
    char token[DATA_TOKEN_LENGTH + 1];
    occupation_profile profile;
    occupation_task_snapshot* tasks;
    occupation_admin_snapshot* admin;
    occupation_engage_snapshot* engage;
    bool online;
    bool authenticated;
    bool default_origin;
};

bool data_http_open(data_http* http, const wchar_t* address);
void data_http_close(data_http* http);
data_response data_http_request(data_http* http, const wchar_t* method, const wchar_t* route, const char* json,
    const char* token, const wchar_t* bootstrap);
bool data_api_address(wchar_t address[DATA_ADDRESS_CAPACITY]);
bool data_store_root(wchar_t root[DATA_ROOT_CAPACITY]);
bool data_store_scope(const char* text, wchar_t* hex, size_t length);
char* data_store_read(const wchar_t* root, const wchar_t* name);
bool data_store_write(const wchar_t* root, const wchar_t* name, const char* plaintext);
bool data_token_valid(const char* token);
bool data_token_create(char token[DATA_TOKEN_LENGTH + 1]);
char* data_enrollment_json(const char* token);
void data_session_adopt(occupation_data* data, const occupation_profile* profile, const char* raw);
bool data_session_task_key(const occupation_profile* profile, wchar_t key[80]);
bool data_session_load_tasks(occupation_data* data);
bool data_task_status_valid(const char* status);
bool data_command_route(wchar_t* route, size_t capacity, const wchar_t* prefix, const char* id, const wchar_t* suffix);
data_response data_command_send(occupation_data* data, const wchar_t* method, const wchar_t* route, const char* json);
bool data_admin_ready(const occupation_data* data);
bool data_admin_finish(occupation_data* data, data_response response, DWORD expected);
void data_engage_destroy(occupation_engage_snapshot* engage);
bool data_engage_domain(const char* domain);
