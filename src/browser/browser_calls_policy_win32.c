/*
 ** browser_calls_policy_win32.c - 5 functions.
 ** browser_calls_url - Allow only the fixed packaged Calls entry points.
 ** browser_calls_frame_starting - Cancel embedded frame navigations.
 ** browser_calls_permission - Defer camera and microphone to the user.
 ** browser_calls_navigation_completed - Notify the app when the session receiver is present.
 ** browser_calls_connect - Map trusted assets and register restrictive policies.
 ** See also: browser_calls_win32.c, browser_location_win32.c.
 */

#include "browser_callback_win32.h"

bool browser_calls_url(const wchar_t* address) {
    return address && (wcscmp(address, L"https://occupation-calls.test/") == 0 ||
        wcscmp(address, L"https://occupation-calls.test/index.html") == 0);
}

BROWSER_CALLBACK(frame_callback, ICoreWebView2NavigationStartingEventHandler,
    0x9adbe429, 0xf36d, 0x432b, { 0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3 })

static HRESULT STDMETHODCALLTYPE browser_calls_frame_starting(ICoreWebView2NavigationStartingEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) {
    (void)self;
    (void)sender;

    return ICoreWebView2NavigationStartingEventArgs_put_Cancel(args, TRUE);
}

BROWSER_CALLBACK_FACTORY(frame_callback, ICoreWebView2NavigationStartingEventHandler, browser_calls_frame_starting)

BROWSER_CALLBACK(permission_callback, ICoreWebView2PermissionRequestedEventHandler,
    0x15e1c6a3, 0xc72a, 0x4df3, { 0x91, 0xd7, 0xd0, 0x97, 0xfb, 0xec, 0x6b, 0xfd })

static HRESULT STDMETHODCALLTYPE browser_calls_permission(ICoreWebView2PermissionRequestedEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2PermissionRequestedEventArgs* args) {
    COREWEBVIEW2_PERMISSION_KIND kind = COREWEBVIEW2_PERMISSION_KIND_UNKNOWN_PERMISSION;
    wchar_t* source = NULL;
    bool approved_origin;
    HRESULT result = S_OK;
    (void)self;
    (void)sender;
    ICoreWebView2PermissionRequestedEventArgs_get_PermissionKind(args, &kind);
    ICoreWebView2PermissionRequestedEventArgs_get_Uri(args, &source);
    approved_origin = source && (browser_calls_url(source) || wcscmp(source, L"https://occupation-calls.test") == 0);
    if (!approved_origin || (kind != COREWEBVIEW2_PERMISSION_KIND_MICROPHONE && kind != COREWEBVIEW2_PERMISSION_KIND_CAMERA)) {
        result = ICoreWebView2PermissionRequestedEventArgs_put_State(args, COREWEBVIEW2_PERMISSION_STATE_DENY);
    }

    CoTaskMemFree(source);

    return result;
}

BROWSER_CALLBACK_FACTORY(permission_callback, ICoreWebView2PermissionRequestedEventHandler, browser_calls_permission)

BROWSER_CALLBACK(calls_ready_callback, ICoreWebView2NavigationCompletedEventHandler,
    0xd33a35bf, 0x1c49, 0x4f98, { 0x93, 0xab, 0x00, 0x6e, 0x05, 0x33, 0xfe, 0x1c })

static HRESULT STDMETHODCALLTYPE browser_calls_navigation_completed(ICoreWebView2NavigationCompletedEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) {
    occupation_browser* browser = ((calls_ready_callback*)self)->browser;
    BOOL succeeded = FALSE;
    wchar_t* source = NULL;
    ICoreWebView2NavigationCompletedEventArgs_get_IsSuccess(args, &succeeded);
    ICoreWebView2_get_Source(sender, &source);
    browser->calls_document_ready = succeeded && browser_calls_url(source);
    CoTaskMemFree(source);
    browser_report(browser);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(calls_ready_callback, ICoreWebView2NavigationCompletedEventHandler, browser_calls_navigation_completed)

HRESULT browser_calls_connect(occupation_browser* browser) {
    static const IID mapping_id = { 0xa0d6df20, 0x3b92, 0x416d, { 0xaa, 0x0c, 0x43, 0x7a, 0x9c, 0x72, 0x78, 0x57 } };
    ICoreWebView2_3* mapping = NULL;
    HRESULT result = ICoreWebView2_QueryInterface(browser->view, &mapping_id, (void**)&mapping);
    if (FAILED(result) || !mapping) {
        return FAILED(result) ? result : E_UNEXPECTED;
    }

    result = ICoreWebView2_3_SetVirtualHostNameToFolderMapping(mapping, L"occupation-calls.test", browser->calls_directory,
        COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY);
    ICoreWebView2_3_Release(mapping);
    if (FAILED(result)) {
        return result;
    }

    BROWSER_SUBSCRIBE(frame_callback, ICoreWebView2NavigationStartingEventHandler,
        ICoreWebView2_add_FrameNavigationStarting, browser->view, browser, frame);
    BROWSER_SUBSCRIBE(permission_callback, ICoreWebView2PermissionRequestedEventHandler,
        ICoreWebView2_add_PermissionRequested, browser->view, browser, permission);
    BROWSER_SUBSCRIBE(calls_ready_callback, ICoreWebView2NavigationCompletedEventHandler,
        ICoreWebView2_add_NavigationCompleted, browser->view, browser, calls_ready);

    return S_OK;
}
