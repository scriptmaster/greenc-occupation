/*
 ** devops_resources_win32.c - 5 functions.
 ** devops_target_id - Recognize a configured broker ID without path syntax.
 ** devops_azure_url - Keep configurable destinations on the official Azure host.
 ** occ_devops_parse_resources - Decode the role-scoped broker catalog.
 ** occ_devops_load_resources - Fetch the catalog with the existing workspace client.
 ** occ_devops_can_shell - Restrict transport to the currently approved user and service.
 ** See also: occupation_devops.h, data_win32.h.
 */

#include "data_win32.h"
#include "data_json.h"
#include "occupation_devops.h"
#include <stdlib.h>
#include <string.h>

bool devops_target_id(const char* id) {
    static const char letters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    size_t length = id ? strlen(id) : 0;
    if (!length || length > 48 || !strchr(letters, id[0])) {
        return false;
    }

    return strspn(id, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == length;
}

static bool devops_azure_url(const char* url, wchar_t output[2049]) {
    static const wchar_t expected[] = L"portal.azure.com";
    URL_COMPONENTS components = {0};
    if (!url || !*url || strchr(url, '\\') || strpbrk(url, "\r\n\t") ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url, -1, output, 2049)) {
        return false;
    }

    components.dwStructSize = sizeof(components);
    components.dwHostNameLength = (DWORD)-1;
    components.dwUserNameLength = (DWORD)-1;
    components.dwPasswordLength = (DWORD)-1;
    return WinHttpCrackUrl(output, 0, 0, &components) &&
        components.nScheme == INTERNET_SCHEME_HTTPS && components.nPort == INTERNET_DEFAULT_HTTPS_PORT &&
        components.dwUserNameLength == 0 && components.dwPasswordLength == 0 &&
        components.dwHostNameLength == _countof(expected) - 1 &&
        _wcsnicmp(components.lpszHostName, expected, _countof(expected) - 1) == 0;
}

bool occ_devops_parse_resources(const char* json, bool allow_cloud, bool allow_shell, occupation_devops_resources* output) {
    data_json doc;
    size_t list, count;
    if (!output) {
        return false;
    }

    *output = (occupation_devops_resources){0};
    if (!json || !data_json_parse(&doc, json)) {
        return false;
    }
    if (doc.tokens[0].kind != DATA_JSON_OBJECT) {
        data_json_free(&doc);
        return false;
    }

    if (allow_cloud) {
        char* azure = data_json_string(&doc, data_json_field(&doc, 0, "azureUrl"));
        if (!devops_azure_url(azure, output->azure_url)) { output->azure_url[0] = L'\0'; }
        free(azure);
    }

    list = data_json_field(&doc, 0, "shells");
    if (allow_shell && data_json_array_count(&doc, list, &count) && count <= OCC_DEVOPS_TARGET_LIMIT) {
        for (size_t position = list + 1, i = 0; i < count; ++i, position = doc.tokens[position].after) {
            occupation_devops_target target = {0};
            char* id = data_json_string(&doc, data_json_field(&doc, position, "id"));
            char* label = data_json_string(&doc, data_json_field(&doc, position, "label"));
            bool unique = devops_target_id(id);
            for (size_t j = 0; unique && j < output->target_count; ++j) {
                unique = strcmp(output->targets[j].id, id) != 0;
            }
            if (unique && label && *label && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                    label, -1, target.label, _countof(target.label))) {
                strcpy(target.id, id);
                output->targets[output->target_count++] = target;
            }

            free(id);
            free(label);
        }
    }

    data_json_free(&doc);

    return true;
}

bool occ_devops_load_resources(occupation_data* data, occupation_devops_resources* resources) {
    if (!resources) {
        return false;
    }

    *resources = (occupation_devops_resources){0};
    if (!data || !data->online || !data->authenticated || !data->profile.approved ||
        !(data->profile.cloud || data->profile.devops) || !data_token_valid(data->token)) {
        return false;
    }

    data_response response = data_http_request(&data->http, L"GET", L"dev/resources", NULL, data->token, NULL);
    bool success = response.status == 200 && occ_devops_parse_resources(response.body, data->profile.cloud,
        data->profile.devops, resources);
    free(response.body);

    return success;
}

bool occ_devops_can_shell(const occupation_data* data, const char* identity) {
    return data && data->default_origin && data->online && data->authenticated && data->profile.approved &&
        data->profile.devops && *data->profile.id && (!identity || strcmp(identity, data->profile.id) == 0) &&
        data_token_valid(data->token);
}
