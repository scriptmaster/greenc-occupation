/*
 ** browser_history_win32.c - 3 functions.
 ** occupation_browser_back - Go back only when WebView2 has a previous entry.
 ** occupation_browser_forward - Go forward only when an entry is available.
 ** occupation_browser_reload - Refresh the active browser document.
 ** See also: browser_win32.h, browser_win32.c.
 */

#include "browser_internal_win32.h"

bool occupation_browser_back(occupation_browser* browser) {
    BOOL available = FALSE;

    return browser && browser->view &&
        SUCCEEDED(ICoreWebView2_get_CanGoBack(browser->view, &available)) && available &&
        SUCCEEDED(ICoreWebView2_GoBack(browser->view));
}

bool occupation_browser_forward(occupation_browser* browser) {
    BOOL available = FALSE;

    return browser && browser->view &&
        SUCCEEDED(ICoreWebView2_get_CanGoForward(browser->view, &available)) && available &&
        SUCCEEDED(ICoreWebView2_GoForward(browser->view));
}

bool occupation_browser_reload(occupation_browser* browser) {
    return browser && browser->view && SUCCEEDED(ICoreWebView2_Reload(browser->view));
}
