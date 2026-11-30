/*
 ** browser_location_win32.c - 5 functions.
 ** browser_source_changed - Report a new top-level page address.
 ** browser_title_changed - Report the current document title for the tab.
 ** browser_history_changed - Report the updated Back and Forward availability.
 ** browser_navigation_starting - Cancel non-web navigations.
 ** browser_location_connect - Subscribe the browser to location and history events.
 ** See also: browser_callback_win32.h, browser_connection_win32.c.
 */

#include "browser_callback_win32.h"

BROWSER_CALLBACK(source_callback, ICoreWebView2SourceChangedEventHandler,
    0x3c067f9f, 0x5388, 0x4772, { 0x8b, 0x48, 0x79, 0xf7, 0xef, 0x1a, 0xb3, 0x7c })

static HRESULT STDMETHODCALLTYPE browser_source_changed(ICoreWebView2SourceChangedEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2SourceChangedEventArgs* args) {
    (void)sender;
    (void)args;
    browser_report(((source_callback*)self)->browser);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(source_callback, ICoreWebView2SourceChangedEventHandler, browser_source_changed)

BROWSER_CALLBACK(title_callback, ICoreWebView2DocumentTitleChangedEventHandler,
    0xf5f2b923, 0x953e, 0x4042, { 0x9f, 0x95, 0xf3, 0xa1, 0x18, 0xe1, 0xaf, 0xd4 })

static HRESULT STDMETHODCALLTYPE browser_title_changed(ICoreWebView2DocumentTitleChangedEventHandler* self,
        ICoreWebView2* sender, IUnknown* args) {
    (void)sender;
    (void)args;
    browser_report(((title_callback*)self)->browser);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(title_callback, ICoreWebView2DocumentTitleChangedEventHandler, browser_title_changed)

BROWSER_CALLBACK(history_callback, ICoreWebView2HistoryChangedEventHandler,
    0xc79a420c, 0xefd9, 0x4058, { 0x92, 0x95, 0x3e, 0x8b, 0x4b, 0xca, 0xb6, 0x45 })

static HRESULT STDMETHODCALLTYPE browser_history_changed(ICoreWebView2HistoryChangedEventHandler* self,
        ICoreWebView2* sender, IUnknown* args) {
    (void)sender;
    (void)args;
    browser_report(((history_callback*)self)->browser);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(history_callback, ICoreWebView2HistoryChangedEventHandler, browser_history_changed)

BROWSER_CALLBACK(navigation_callback, ICoreWebView2NavigationStartingEventHandler,
    0x9adbe429, 0xf36d, 0x432b, { 0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3 })

static HRESULT STDMETHODCALLTYPE browser_navigation_starting(ICoreWebView2NavigationStartingEventHandler* self,
        ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) {
    occupation_browser* browser = ((navigation_callback*)self)->browser;
    wchar_t* address = NULL;
    HRESULT result = ICoreWebView2NavigationStartingEventArgs_get_Uri(args, &address);
    /* WebView2 can surface NavigateToString as a data URI before committing about:blank. */
    bool inline_html = browser->inline_requested && address && wcsncmp(address, L"data:text/html", 14) == 0;
    bool allowed = SUCCEEDED(result) && (inline_html || browser_address_allowed(browser, address, true));
    browser->inline_requested = false;
    (void)sender;
    if (!allowed) {
        ICoreWebView2NavigationStartingEventArgs_put_Cancel(args, TRUE);
    } else if (browser->calls_directory) {
        browser->calls_document_ready = false;
    }

    CoTaskMemFree(address);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(navigation_callback, ICoreWebView2NavigationStartingEventHandler, browser_navigation_starting)

HRESULT browser_location_connect(occupation_browser* browser) {
    BROWSER_SUBSCRIBE(navigation_callback, ICoreWebView2NavigationStartingEventHandler,
        ICoreWebView2_add_NavigationStarting, browser->view, browser, navigation);
    BROWSER_SUBSCRIBE(source_callback, ICoreWebView2SourceChangedEventHandler,
        ICoreWebView2_add_SourceChanged, browser->view, browser, source);
    BROWSER_SUBSCRIBE(title_callback, ICoreWebView2DocumentTitleChangedEventHandler,
        ICoreWebView2_add_DocumentTitleChanged, browser->view, browser, title);
    BROWSER_SUBSCRIBE(history_callback, ICoreWebView2HistoryChangedEventHandler,
        ICoreWebView2_add_HistoryChanged, browser->view, browser, history);

    return S_OK;
}
