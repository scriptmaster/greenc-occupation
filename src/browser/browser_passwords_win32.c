/*
 ** browser_passwords_win32.c - 5 functions.
 ** passwords_add_ref - Retain the asynchronous completion handler.
 ** passwords_release - Return the handler's resources.
 ** passwords_query - Supply the exact WebView2 completion interface.
 ** passwords_completed - Deliver the selected-profile operation's result.
 ** occupation_browser_clear_passwords - Clear only password-autosave data.
 ** See also: browser_win32.h, browser_connection_win32.c.
 */

#include "browser_internal_win32.h"

typedef struct browser_password_clear {
    ICoreWebView2ClearBrowsingDataCompletedHandler interface_value;
    volatile LONG references;
    occupation_browser* browser;
    void* context;
    void (*completed)(void* context, HRESULT status);
} browser_password_clear;

static ULONG STDMETHODCALLTYPE passwords_add_ref(ICoreWebView2ClearBrowsingDataCompletedHandler* self) {
    return (ULONG)InterlockedIncrement(&((browser_password_clear*)self)->references);
}

static ULONG STDMETHODCALLTYPE passwords_release(ICoreWebView2ClearBrowsingDataCompletedHandler* self) {
    browser_password_clear* handler = (browser_password_clear*)self;
    LONG count = InterlockedDecrement(&handler->references);
    if (count == 0) {
        browser_release(handler->browser);
        free(handler);
    }

    return (ULONG)count;
}

static HRESULT STDMETHODCALLTYPE passwords_query(ICoreWebView2ClearBrowsingDataCompletedHandler* self,
        REFIID id, void** out) {
    static const IID expected = { 0xe9710a06, 0x1d1d, 0x49b2, { 0x82, 0x34, 0x22, 0x6f, 0x35, 0x84, 0x6a, 0xe5 } };
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &expected)) {
        return E_NOINTERFACE;
    }

    *out = self;
    passwords_add_ref(self);

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE passwords_completed(ICoreWebView2ClearBrowsingDataCompletedHandler* self, HRESULT status) {
    browser_password_clear* handler = (browser_password_clear*)self;
    if (handler->browser->config.parent && handler->completed) {
        handler->completed(handler->context, status);
    }

    return S_OK;
}

HRESULT occupation_browser_clear_passwords(occupation_browser* browser, void* context,
        void (*completed)(void* context, HRESULT status)) {
    static const IID view_id = { 0xf75f09a8, 0x667e, 0x4983, { 0x88, 0xd6, 0xc8, 0x77, 0x3f, 0x31, 0x5e, 0x84 } };
    static const IID profile_id = { 0xfa740d4b, 0x5eae, 0x4344, { 0xa8, 0xad, 0x74, 0xbe, 0x31, 0x92, 0x53, 0x97 } };
    static ICoreWebView2ClearBrowsingDataCompletedHandlerVtbl vtable = {
        passwords_query, passwords_add_ref, passwords_release, passwords_completed
    };
    ICoreWebView2_13* view = NULL;
    ICoreWebView2Profile* profile = NULL;
    ICoreWebView2Profile2* data = NULL;
    browser_password_clear* handler;
    HRESULT result;
    if (!browser || !browser->view || browser->calls_directory || browser->allows) {
        return E_INVALIDARG;
    }

    result = ICoreWebView2_QueryInterface(browser->view, &view_id, (void**)&view);
    if (SUCCEEDED(result)) {
        result = ICoreWebView2_13_get_Profile(view, &profile);
        ICoreWebView2_13_Release(view);
    }
    if (SUCCEEDED(result) && profile) {
        result = ICoreWebView2Profile_QueryInterface(profile, &profile_id, (void**)&data);
        ICoreWebView2Profile_Release(profile);
    }
    if (FAILED(result) || !data) {
        return FAILED(result) ? result : E_UNEXPECTED;
    }

    handler = calloc(1, sizeof(*handler));
    result = E_OUTOFMEMORY;
    if (handler) {
        handler->interface_value.lpVtbl = &vtable;
        handler->references = 1;
        handler->browser = browser;
        handler->context = context;
        handler->completed = completed;
        browser_retain(browser);
        result = ICoreWebView2Profile2_ClearBrowsingData(data, COREWEBVIEW2_BROWSING_DATA_KINDS_PASSWORD_AUTOSAVE,
            &handler->interface_value);
        passwords_release(&handler->interface_value);
    }

    ICoreWebView2Profile2_Release(data);

    return result;
}
