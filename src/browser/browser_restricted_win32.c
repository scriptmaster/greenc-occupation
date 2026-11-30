/*
 ** browser_restricted_win32.c - 5 functions.
 ** restricted_frame_starting - Enforce channel policy in embedded frames.
 ** restricted_permission - Deny browser permissions in company channels.
 ** restricted_document - Block document requests outside the active grant.
 ** restricted_download - Cancel downloads from a restricted channel.
 ** browser_restricted_connect - Install the channel's isolation handlers.
 ** See also: browser_location_win32.c, browser_connection_win32.c.
 */

#include "browser_callback_win32.h"

BROWSER_CALLBACK(restricted_frame, ICoreWebView2NavigationStartingEventHandler,
    0x9adbe429, 0xf36d, 0x432b, { 0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3 })

static HRESULT STDMETHODCALLTYPE restricted_frame_starting(ICoreWebView2NavigationStartingEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) {
    wchar_t* address = NULL;
    HRESULT result = ICoreWebView2NavigationStartingEventArgs_get_Uri(args, &address);
    (void)sender;
    if (FAILED(result) || !browser_address_allowed(((restricted_frame*)self)->browser, address, true)) {
        ICoreWebView2NavigationStartingEventArgs_put_Cancel(args, TRUE);
    }

    CoTaskMemFree(address);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(restricted_frame, ICoreWebView2NavigationStartingEventHandler, restricted_frame_starting)

BROWSER_CALLBACK(restricted_access, ICoreWebView2PermissionRequestedEventHandler,
    0x15e1c6a3, 0xc72a, 0x4df3, { 0x91, 0xd7, 0xd0, 0x97, 0xfb, 0xec, 0x6b, 0xfd })

static HRESULT STDMETHODCALLTYPE restricted_permission(ICoreWebView2PermissionRequestedEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2PermissionRequestedEventArgs* args) {
    (void)self;
    (void)sender;

    return ICoreWebView2PermissionRequestedEventArgs_put_State(args, COREWEBVIEW2_PERMISSION_STATE_DENY);
}

BROWSER_CALLBACK_FACTORY(restricted_access, ICoreWebView2PermissionRequestedEventHandler, restricted_permission)

BROWSER_CALLBACK(restricted_request, ICoreWebView2WebResourceRequestedEventHandler,
    0xab00b74c, 0x15f1, 0x4646, { 0x80, 0xe8, 0xe7, 0x63, 0x41, 0xd2, 0x5d, 0x71 })

static HRESULT STDMETHODCALLTYPE restricted_document(ICoreWebView2WebResourceRequestedEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2WebResourceRequestedEventArgs* args) {
    occupation_browser* browser = ((restricted_request*)self)->browser;
    ICoreWebView2WebResourceRequest* request = NULL;
    ICoreWebView2WebResourceResponse* response = NULL;
    wchar_t* uri = NULL;
    HRESULT result;
    (void)sender;
    if (!browser->config.parent || !browser->environment) {
        return E_ABORT;
    }

    result = ICoreWebView2WebResourceRequestedEventArgs_get_Request(args, &request);
    if (SUCCEEDED(result) && request) {
        ICoreWebView2WebResourceRequest_get_Uri(request, &uri);
        ICoreWebView2WebResourceRequest_Release(request);
    }

    bool allowed = browser_address_allowed(browser, uri, false);
    CoTaskMemFree(uri);
    if (allowed) {
        return S_OK;
    }

    result = ICoreWebView2Environment_CreateWebResourceResponse(browser->environment, NULL, 403,
        L"Destination outside approved channel", L"Cache-Control: no-store\r\n", &response);
    if (SUCCEEDED(result) && response) {
        result = ICoreWebView2WebResourceRequestedEventArgs_put_Response(args, response);
        ICoreWebView2WebResourceResponse_Release(response);
    }

    return result;
}

BROWSER_CALLBACK_FACTORY(restricted_request, ICoreWebView2WebResourceRequestedEventHandler, restricted_document)

BROWSER_CALLBACK(restricted_file, ICoreWebView2DownloadStartingEventHandler,
    0xefedc989, 0xc396, 0x41ca, { 0x83, 0xf7, 0x07, 0xf8, 0x45, 0xa5, 0x57, 0x24 })

static HRESULT STDMETHODCALLTYPE restricted_download(ICoreWebView2DownloadStartingEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2DownloadStartingEventArgs* args) {
    (void)self;
    (void)sender;
    ICoreWebView2DownloadStartingEventArgs_put_Handled(args, TRUE);

    return ICoreWebView2DownloadStartingEventArgs_put_Cancel(args, TRUE);
}

BROWSER_CALLBACK_FACTORY(restricted_file, ICoreWebView2DownloadStartingEventHandler, restricted_download)

HRESULT browser_restricted_connect(occupation_browser* browser) {
    static const IID downloads_id = { 0x20d02d59, 0x6df2, 0x42dc, { 0xbd, 0x06, 0xf9, 0x8a, 0x69, 0x4b, 0x13, 0x02 } };
    HRESULT result = ICoreWebView2_QueryInterface(browser->view, &downloads_id, (void**)&browser->downloads);
    if (FAILED(result) || !browser->downloads || !browser->environment) {
        return FAILED(result) ? result : E_UNEXPECTED;
    }

    result = ICoreWebView2_AddWebResourceRequestedFilter(browser->view, L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT);
    if (FAILED(result)) {
        return result;
    }

    BROWSER_SUBSCRIBE(restricted_request, ICoreWebView2WebResourceRequestedEventHandler,
        ICoreWebView2_add_WebResourceRequested, browser->view, browser, resource);
    BROWSER_SUBSCRIBE(restricted_frame, ICoreWebView2NavigationStartingEventHandler,
        ICoreWebView2_add_FrameNavigationStarting, browser->view, browser, frame);
    BROWSER_SUBSCRIBE(restricted_access, ICoreWebView2PermissionRequestedEventHandler,
        ICoreWebView2_add_PermissionRequested, browser->view, browser, permission);
    BROWSER_SUBSCRIBE(restricted_file, ICoreWebView2DownloadStartingEventHandler,
        ICoreWebView2_4_add_DownloadStarting, browser->downloads, browser, download);

    return S_OK;
}
