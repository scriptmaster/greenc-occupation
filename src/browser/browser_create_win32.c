/*
 ** browser_create_win32.c - 4 functions.
 ** browser_create - Own startup inputs and request the runtime.
 ** occupation_browser_create - Start an ordinary browser controller.
 ** occupation_browser_calls_create - Start a controller pinned to local Calls.
 ** occupation_browser_create_restricted - Require an HTTPS policy for a channel controller.
 ** See also: browser_win32.h, browser_start_win32.c.
 */

#include "browser_internal_win32.h"

static occupation_browser* browser_create(const occupation_browser_config* config, const wchar_t* address,
        const wchar_t* calls_directory, const wchar_t* calls_script,
        bool (*allows)(void* context, const wchar_t* address), HRESULT* error) {
    occupation_browser* browser;
    HRESULT result = E_INVALIDARG;
    if (error) { *error = result; }
    if (!config || !config->parent || !config->profile_directory || !*config->profile_directory ||
        !browser_http_address(address)) {
        return NULL;
    }

    browser = calloc(1, sizeof(*browser));
    if (!browser) {
        if (error) { *error = E_OUTOFMEMORY; }
        return NULL;
    }

    browser->references = 1;
    browser->config = *config;
    browser->allows = allows;
    browser->profile = _wcsdup(config->profile_directory);
    browser->pending_address = _wcsdup(address);
    browser->config.profile_directory = browser->profile;
    browser->config.initial_address = NULL;
    if (calls_directory) {
        browser->calls_directory = _wcsdup(calls_directory);
        browser->calls_script = _wcsdup(calls_script);
    }

    browser->state = OCCUPATION_BROWSER_INITIALIZING;
    if (!browser->profile || !browser->pending_address || (calls_directory && (!browser->calls_directory || !browser->calls_script))) {
        result = E_OUTOFMEMORY;
    } else if (browser_address_allowed(browser, address, true)) {
        result = browser_start(browser);
    }
    if (error) { *error = result; }
    if (FAILED(result)) {
        occupation_browser_destroy(browser);
        return NULL;
    }

    return browser;
}

occupation_browser* occupation_browser_create(const occupation_browser_config* config, HRESULT* error) {
    const wchar_t* address = config && config->initial_address && *config->initial_address
        ? config->initial_address : L"about:blank";

    return browser_create(config, address, NULL, NULL, NULL, error);
}

occupation_browser* occupation_browser_calls_create(const occupation_browser_config* config,
        const wchar_t* assets_directory, const wchar_t* document_created_script, HRESULT* error) {
    DWORD attributes = assets_directory && *assets_directory ? GetFileAttributesW(assets_directory) : INVALID_FILE_ATTRIBUTES;
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) || !document_created_script) {
        if (error) { *error = E_INVALIDARG; }
        return NULL;
    }

    return browser_create(config, L"https://occupation-calls.test/index.html", assets_directory, document_created_script, NULL, error);
}

occupation_browser* occupation_browser_create_restricted(const occupation_browser_config* config,
        bool (*allows)(void* context, const wchar_t* address), HRESULT* error) {
    const wchar_t* address = config && config->initial_address && *config->initial_address
        ? config->initial_address : L"about:blank";
    if (!allows) {
        if (error) { *error = E_INVALIDARG; }
        return NULL;
    }

    return browser_create(config, address, NULL, NULL, allows, error);
}
