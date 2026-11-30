/*
 ** browser_win32.c - 4 functions.
 ** occupation_browser_destroy - Invalidate the parent and release the active view.
 ** occupation_browser_layout - Cache or apply parent-relative pixel bounds.
 ** occupation_browser_navigate - Save or load a supported address.
 ** occupation_browser_show_html - Show inline HTML after the view is ready.
 ** See also: browser_win32.h, browser_start_win32.c.
 */

#include "browser_internal_win32.h"

void occupation_browser_destroy(occupation_browser* browser) {
    if (!browser || !browser->config.parent) {
        return;
    }

    browser->config.parent = NULL;
    browser->config.status_changed = NULL;
    browser->config.popup_requested = NULL;
    browser_close(browser);
    browser_release(browser);
}

void occupation_browser_layout(occupation_browser* browser, RECT bounds, bool visible) {
    if (!browser || !browser->config.parent) {
        return;
    }

    browser->bounds = bounds;
    browser->visible = visible && bounds.left < bounds.right && bounds.top < bounds.bottom;
    if (browser->controller) {
        ICoreWebView2Controller_put_Bounds(browser->controller, bounds);
        ICoreWebView2Controller_put_IsVisible(browser->controller, browser->visible);
    }
}

bool occupation_browser_navigate(occupation_browser* browser, const wchar_t* address) {
    wchar_t* copy;
    if (!browser || !browser->config.parent ||
        !browser_address_allowed(browser, address, true)) {
        return false;
    }

    if (browser->state == OCCUPATION_BROWSER_READY && browser->view) {
        return SUCCEEDED(ICoreWebView2_Navigate(browser->view, address));
    }
    if (browser->state != OCCUPATION_BROWSER_INITIALIZING) {
        return false;
    }

    copy = _wcsdup(address);
    if (!copy) {
        return false;
    }

    free(browser->pending_address);
    browser->pending_address = copy;

    return true;
}

bool occupation_browser_show_html(occupation_browser* browser, const wchar_t* html) {
    wchar_t* source = NULL;
    bool blank;
    HRESULT status;
    if (!browser || browser->calls_directory || browser->allows ||
        browser->state != OCCUPATION_BROWSER_READY || !browser->view || !html) {
        return false;
    }

    status = ICoreWebView2_get_Source(browser->view, &source);
    blank = SUCCEEDED(status) && source && wcscmp(source, L"about:blank") == 0;
    CoTaskMemFree(source);
    if (!blank) {
        return false;
    }

    browser->inline_requested = true;
    status = ICoreWebView2_NavigateToString(browser->view, html);
    if (FAILED(status)) { browser->inline_requested = false; }

    return SUCCEEDED(status);
}
