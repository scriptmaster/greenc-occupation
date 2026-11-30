/*
 ** browser_state_win32.c - 5 functions.
 ** browser_retain - Add a reference held by a callback or active event.
 ** browser_release - Free state once all references have been returned.
 ** browser_report - Report the current navigation state to the application.
 ** browser_http_address - Permit embedded HTTP or HTTPS and the blank page.
 ** browser_address_allowed - Check the correct current policy for this controller.
 ** See also: browser_internal_win32.h, browser_win32.c.
 */

#include "browser_internal_win32.h"

void browser_retain(occupation_browser* browser) {
    InterlockedIncrement(&browser->references);
}

void browser_release(occupation_browser* browser) {
    if (InterlockedDecrement(&browser->references) != 0) {
        return;
    }

    free(browser->profile);
    free(browser->pending_address);
    free(browser->calls_directory);
    if (browser->calls_script) {
        SecureZeroMemory(browser->calls_script, wcslen(browser->calls_script) * sizeof(wchar_t));
        free(browser->calls_script);
    }
    free(browser);
}

void browser_report(occupation_browser* browser) {
    occupation_browser_status status;
    wchar_t* source = NULL;
    wchar_t* title = NULL;
    BOOL can_back = FALSE;
    BOOL can_forward = FALSE;
    if (!browser->config.parent || !browser->config.status_changed) {
        return;
    }

    if (browser->view) {
        ICoreWebView2_get_Source(browser->view, &source);
        ICoreWebView2_get_DocumentTitle(browser->view, &title);
        ICoreWebView2_get_CanGoBack(browser->view, &can_back);
        ICoreWebView2_get_CanGoForward(browser->view, &can_forward);
    }

    status = (occupation_browser_status) {
        browser->state, browser->error, source ? source : L"", title ? title : L"",
        can_back != FALSE, can_forward != FALSE
    };
    browser->config.status_changed(browser->config.context, &status);
    CoTaskMemFree(source);
    CoTaskMemFree(title);
}

bool browser_http_address(const wchar_t* address) {
    if (!address) {
        return false;
    }

    return (_wcsnicmp(address, L"https://", 8) == 0 && address[8] != L'\0') ||
        (_wcsnicmp(address, L"http://", 7) == 0 && address[7] != L'\0') ||
        wcscmp(address, L"about:blank") == 0;
}

bool browser_address_allowed(const occupation_browser* browser, const wchar_t* address, bool allow_blank) {
    if (!address) {
        return false;
    }
    if (browser->calls_directory) {
        return browser_calls_url(address);
    }
    if (browser->allows) {
        return (allow_blank && wcscmp(address, L"about:blank") == 0) ||
            (_wcsnicmp(address, L"https://", 8) == 0 && address[8] != L'\0' &&
                browser->allows(browser->config.context, address));
    }

    return browser_http_address(address);
}
