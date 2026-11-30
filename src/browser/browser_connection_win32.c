/*
 ** browser_connection_win32.c - 4 functions.
 ** browser_settings - Limit native interop and enable browser autofill.
 ** browser_configure - Attach and configure the browser controller.
 ** browser_events_disconnect - Remove registered event handlers.
 ** browser_close - Close the browser controller and release native references.
 ** See also: browser_start_win32.c, browser_internal_win32.h.
 */

#include "browser_internal_win32.h"

static HRESULT browser_settings(occupation_browser* browser) {
    static const IID settings4_id =
        { 0xcb56846c, 0x4168, 0x4d53, { 0xb0, 0x4f, 0x03, 0xb6, 0xd6, 0x79, 0x6f, 0xf2 } };
    ICoreWebView2Settings* settings = NULL;
    ICoreWebView2Settings4* autofill = NULL;
    bool calls = browser->calls_directory != NULL;
    bool restricted = browser->allows != NULL;
    HRESULT result = ICoreWebView2_get_Settings(browser->view, &settings);
    if (FAILED(result) || !settings) {
        return FAILED(result) ? result : E_UNEXPECTED;
    }

    result = ICoreWebView2Settings_put_AreHostObjectsAllowed(settings, FALSE);
    if (SUCCEEDED(result)) {
        result = ICoreWebView2Settings_put_IsWebMessageEnabled(settings, calls);
    }
    if (SUCCEEDED(result)) {
        result = ICoreWebView2Settings_put_AreDevToolsEnabled(settings, FALSE);
    }
    if (SUCCEEDED(result) && (calls || restricted)) {
        result = ICoreWebView2Settings_put_AreDefaultContextMenusEnabled(settings, FALSE);
    }
    if (SUCCEEDED(result) &&
        SUCCEEDED(ICoreWebView2Settings_QueryInterface(settings, &settings4_id, (void**)&autofill))) {
        result = ICoreWebView2Settings4_put_IsPasswordAutosaveEnabled(autofill, !calls && !restricted);
        if (SUCCEEDED(result)) {
            result = ICoreWebView2Settings4_put_IsGeneralAutofillEnabled(autofill, !calls && !restricted);
        }
        if (SUCCEEDED(result) && restricted) {
            result = ICoreWebView2Settings4_put_AreBrowserAcceleratorKeysEnabled(autofill, FALSE);
        }

        ICoreWebView2Settings4_Release(autofill);
    } else if (SUCCEEDED(result) && restricted) {
        result = E_NOINTERFACE;
    }

    ICoreWebView2Settings_Release(settings);

    return result;
}

HRESULT browser_configure(occupation_browser* browser, ICoreWebView2Controller* controller) {
    HRESULT result;
    browser->controller = controller;
    ICoreWebView2Controller_AddRef(controller);
    result = ICoreWebView2Controller_get_CoreWebView2(controller, &browser->view);
    if (FAILED(result) || !browser->view) {
        return FAILED(result) ? result : E_UNEXPECTED;
    }

    result = browser_settings(browser);
    if (SUCCEEDED(result)) { result = browser_location_connect(browser); }
    if (SUCCEEDED(result)) { result = browser_popup_connect(browser); }
    if (SUCCEEDED(result) && browser->calls_directory) { result = browser_calls_connect(browser); }
    if (SUCCEEDED(result) && browser->allows) { result = browser_restricted_connect(browser); }
    if (SUCCEEDED(result)) {
        occupation_browser_layout(browser, browser->bounds, browser->visible);
    }

    return result;
}

void browser_events_disconnect(occupation_browser* browser) {
    browser->calls_document_ready = false;
    if (browser->resource_connected) {
        ICoreWebView2_remove_WebResourceRequested(browser->view, browser->resource_token);
        ICoreWebView2_RemoveWebResourceRequestedFilter(browser->view, L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT);
        browser->resource_connected = false;
    }
    if (browser->download_connected) {
        ICoreWebView2_4_remove_DownloadStarting(browser->downloads, browser->download_token);
        browser->download_connected = false;
    }
    if (browser->calls_ready_connected) {
        ICoreWebView2_remove_NavigationCompleted(browser->view, browser->calls_ready_token);
        browser->calls_ready_connected = false;
    }
    if (browser->permission_connected) {
        ICoreWebView2_remove_PermissionRequested(browser->view, browser->permission_token);
        browser->permission_connected = false;
    }
    if (browser->frame_connected) {
        ICoreWebView2_remove_FrameNavigationStarting(browser->view, browser->frame_token);
        browser->frame_connected = false;
    }
    if (browser->external_connected) {
        ICoreWebView2_18_remove_LaunchingExternalUriScheme(browser->external_urls, browser->external_token);
        browser->external_connected = false;
    }
    if (browser->popup_connected) {
        ICoreWebView2_remove_NewWindowRequested(browser->view, browser->popup_token);
        browser->popup_connected = false;
    }
    if (browser->navigation_connected) {
        ICoreWebView2_remove_NavigationStarting(browser->view, browser->navigation_token);
        browser->navigation_connected = false;
    }
    if (browser->source_connected) {
        ICoreWebView2_remove_SourceChanged(browser->view, browser->source_token);
        browser->source_connected = false;
    }
    if (browser->title_connected) {
        ICoreWebView2_remove_DocumentTitleChanged(browser->view, browser->title_token);
        browser->title_connected = false;
    }
    if (browser->history_connected) {
        ICoreWebView2_remove_HistoryChanged(browser->view, browser->history_token);
        browser->history_connected = false;
    }
}

void browser_close(occupation_browser* browser) {
    browser_events_disconnect(browser);
    if (browser->downloads) {
        ICoreWebView2_4_Release(browser->downloads);
        browser->downloads = NULL;
    }
    if (browser->environment) {
        ICoreWebView2Environment_Release(browser->environment);
        browser->environment = NULL;
    }
    if (browser->external_urls) {
        ICoreWebView2_18_Release(browser->external_urls);
        browser->external_urls = NULL;
    }
    if (browser->controller) {
        ICoreWebView2Controller_Close(browser->controller);
        ICoreWebView2Controller_Release(browser->controller);
        browser->controller = NULL;
    }
    if (browser->view) {
        ICoreWebView2_Release(browser->view);
        browser->view = NULL;
    }
}
