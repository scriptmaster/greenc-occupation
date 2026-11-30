/*
 ** browser_popup_win32.c - 4 functions.
 ** browser_popup_size - Read the dimensions requested by website popup code.
 ** browser_popup_requested - Cancel the browser's popup and report it to the host.
 ** browser_external_requested - Keep external protocol links inside the app.
 ** browser_popup_connect - Register popup containment for an active view.
 ** See also: browser_callback_win32.h, browser_connection_win32.c.
 */

#include "browser_callback_win32.h"

static void browser_popup_size(ICoreWebView2NewWindowRequestedEventArgs* args, occupation_browser_popup* popup) {
    ICoreWebView2WindowFeatures* features = NULL;
    BOOL sized = FALSE;
    if (FAILED(ICoreWebView2NewWindowRequestedEventArgs_get_WindowFeatures(args, &features)) || !features) {
        return;
    }

    if (SUCCEEDED(ICoreWebView2WindowFeatures_get_HasSize(features, &sized)) && sized) {
        ICoreWebView2WindowFeatures_get_Width(features, &popup->width);
        ICoreWebView2WindowFeatures_get_Height(features, &popup->height);
    }

    ICoreWebView2WindowFeatures_Release(features);
}

BROWSER_CALLBACK(popup_callback, ICoreWebView2NewWindowRequestedEventHandler,
    0xd4c185fe, 0xc81c, 0x4989, { 0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51 })

static HRESULT STDMETHODCALLTYPE browser_popup_requested(ICoreWebView2NewWindowRequestedEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) {
    occupation_browser* browser = ((popup_callback*)self)->browser;
    occupation_browser_popup popup = {0};
    wchar_t* address = NULL;
    BOOL initiated = FALSE;
    (void)sender;
    ICoreWebView2NewWindowRequestedEventArgs_put_Handled(args, TRUE);
    if (!browser->config.parent || browser->calls_directory || browser->allows || !browser->config.popup_requested) {
        return S_OK;
    }

    if (SUCCEEDED(ICoreWebView2NewWindowRequestedEventArgs_get_Uri(args, &address)) && browser_http_address(address)) {
        ICoreWebView2NewWindowRequestedEventArgs_get_IsUserInitiated(args, &initiated);
        popup.address = address;
        popup.user_initiated = initiated != FALSE;
        browser_popup_size(args, &popup);
        browser->config.popup_requested(browser->config.context, &popup);
    }

    CoTaskMemFree(address);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(popup_callback, ICoreWebView2NewWindowRequestedEventHandler, browser_popup_requested)

BROWSER_CALLBACK(external_callback, ICoreWebView2LaunchingExternalUriSchemeEventHandler,
    0x74f712e0, 0x8165, 0x43a9, { 0xa1, 0x3f, 0x0c, 0xce, 0x59, 0x7e, 0x75, 0xdf })

static HRESULT STDMETHODCALLTYPE browser_external_requested(ICoreWebView2LaunchingExternalUriSchemeEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2LaunchingExternalUriSchemeEventArgs* args) {
    (void)self;
    (void)sender;

    return ICoreWebView2LaunchingExternalUriSchemeEventArgs_put_Cancel(args, TRUE);
}

BROWSER_CALLBACK_FACTORY(external_callback, ICoreWebView2LaunchingExternalUriSchemeEventHandler, browser_external_requested)

HRESULT browser_popup_connect(occupation_browser* browser) {
    static const IID external_id = { 0x7a626017, 0x28be, 0x49b2, { 0xb8, 0x65, 0x3b, 0xa2, 0xb3, 0x52, 0x2d, 0x90 } };
    BROWSER_SUBSCRIBE(popup_callback, ICoreWebView2NewWindowRequestedEventHandler,
        ICoreWebView2_add_NewWindowRequested, browser->view, browser, popup);
    if (SUCCEEDED(ICoreWebView2_QueryInterface(browser->view, &external_id, (void**)&browser->external_urls))) {
        BROWSER_SUBSCRIBE(external_callback, ICoreWebView2LaunchingExternalUriSchemeEventHandler,
            ICoreWebView2_18_add_LaunchingExternalUriScheme, browser->external_urls, browser, external);
    }

    return S_OK;
}
