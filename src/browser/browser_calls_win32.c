/*
 ** browser_calls_win32.c - 5 functions.
 ** browser_calls_guard - Confine app-owned scripts to the exact Calls page.
 ** browser_calls_script_installed - Finish startup after script registration.
 ** browser_calls_install - Register a guarded document initialization script.
 ** occupation_browser_calls_execute - Send a trusted app-owned session update.
 ** occupation_browser_calls_post_session - Deliver JSON without constructing a script.
 ** See also: browser_calls_policy_win32.c, browser_start_win32.c.
 */

#include "browser_callback_win32.h"

static wchar_t* browser_calls_guard(const wchar_t* script, bool install_receiver) {
    static const wchar_t prefix[] = L"if (top === self && location.origin === 'https://occupation-calls.test' && "
        L"(location.pathname === '/index.html' || location.pathname === '/')) {\n";
    static const wchar_t session_receiver[] =
        L"\nchrome.webview.addEventListener('message', ({data}) => {\n"
        L"if (!data || !Object.prototype.hasOwnProperty.call(data, 'session')) return;\n"
        L"globalThis.occupationNativeAuth = data.session;\n"
        L"globalThis.occupationPendingResume = data.resume ?? null;\n"
        L"window.dispatchEvent(new Event('occupation-session'));\n"
        L"});\n";
    static const wchar_t suffix[] = L"\n}";
    const size_t script_length = wcslen(script);
    const size_t prefix_length = _countof(prefix) - 1;
    const size_t receiver_length = install_receiver ? _countof(session_receiver) - 1 : 0;
    const size_t length = prefix_length + script_length + receiver_length + _countof(suffix);
    wchar_t* wrapped;
    if (script_length > 512 * 1024) {
        return NULL;
    }

    wrapped = malloc(length * sizeof(*wrapped));
    if (wrapped) {
        wmemcpy(wrapped, prefix, prefix_length);
        wmemcpy(wrapped + prefix_length, script, script_length);
        wmemcpy(wrapped + prefix_length + script_length, session_receiver, receiver_length);
        wmemcpy(wrapped + prefix_length + script_length + receiver_length, suffix, _countof(suffix));
    }

    return wrapped;
}

BROWSER_CALLBACK(script_callback, ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,
    0xb99369f3, 0x9b11, 0x47b5, { 0xbc, 0x6f, 0x8e, 0x78, 0x95, 0xfc, 0xea, 0x17 })

static HRESULT STDMETHODCALLTYPE browser_calls_script_installed(
        ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler* self, HRESULT result, LPCWSTR id) {
    occupation_browser* browser = ((script_callback*)self)->browser;
    (void)id;
    browser_retain(browser);
    browser_finish_initialization(browser, result);
    browser_release(browser);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(script_callback, ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,
    browser_calls_script_installed)

HRESULT browser_calls_install(occupation_browser* browser) {
    wchar_t* script = browser_calls_guard(browser->calls_script, true);
    ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler* handler;
    HRESULT result = E_OUTOFMEMORY;
    if (!script) {
        return E_OUTOFMEMORY;
    }

    handler = script_callback_create(browser);
    if (handler) {
        result = ICoreWebView2_AddScriptToExecuteOnDocumentCreated(browser->view, script, handler);
        ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler_Release(handler);
    }

    SecureZeroMemory(script, wcslen(script) * sizeof(*script));
    free(script);

    return result;
}

HRESULT occupation_browser_calls_execute(occupation_browser* browser, const wchar_t* script) {
    wchar_t* source = NULL;
    wchar_t* guarded;
    bool allowed;
    HRESULT result;
    if (!browser || !browser->calls_directory || !script) {
        return E_INVALIDARG;
    }
    if (!browser->calls_document_ready || !browser->view) {
        return E_PENDING;
    }

    result = ICoreWebView2_get_Source(browser->view, &source);
    allowed = SUCCEEDED(result) && browser_calls_url(source);
    CoTaskMemFree(source);
    if (!allowed) {
        return E_ACCESSDENIED;
    }

    guarded = browser_calls_guard(script, false);
    if (!guarded) {
        return E_OUTOFMEMORY;
    }

    result = ICoreWebView2_ExecuteScript(browser->view, guarded, NULL);
    SecureZeroMemory(guarded, wcslen(guarded) * sizeof(*guarded));
    free(guarded);

    return result;
}

HRESULT occupation_browser_calls_post_session(occupation_browser* browser, const wchar_t* json) {
    wchar_t* source = NULL;
    bool allowed;
    HRESULT result;
    if (!browser || !browser->calls_directory || !json) {
        return E_INVALIDARG;
    }
    if (!browser->calls_document_ready || !browser->view) {
        return E_PENDING;
    }

    result = ICoreWebView2_get_Source(browser->view, &source);
    allowed = SUCCEEDED(result) && browser_calls_url(source);
    CoTaskMemFree(source);
    if (!allowed) {
        return E_ACCESSDENIED;
    }

    return ICoreWebView2_PostWebMessageAsJson(browser->view, json);
}
