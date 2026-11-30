/*
 ** browser_start_win32.c - 4 functions.
 ** browser_finish_initialization - Navigate after the runtime and optional script are ready.
 ** controller_completed - Set up the browser and navigate to its initial page.
 ** environment_completed - Create a controller for the live parent window.
 ** browser_start - Start asynchronous WebView2 initialization.
 ** See also: browser_callback_win32.h, browser_connection_win32.c.
 */

#include "browser_callback_win32.h"

BROWSER_CALLBACK(controller_callback, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
    0x6c4819f3, 0xc9b7, 0x4260, { 0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7, 0xf6, 0x8c })

void browser_finish_initialization(occupation_browser* browser, HRESULT result) {
    if (!browser->config.parent) {
        return;
    }

    if (SUCCEEDED(result)) {
        browser->state = OCCUPATION_BROWSER_READY;
        result = ICoreWebView2_Navigate(browser->view, browser->pending_address);
    }
    if (FAILED(result) && browser->config.parent) {
        browser_close(browser);
        browser->error = result;
        browser->state = OCCUPATION_BROWSER_FAILED;
    }

    browser_report(browser);
}

static HRESULT STDMETHODCALLTYPE controller_completed(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* self,
        HRESULT result, ICoreWebView2Controller* controller) {
    occupation_browser* browser = ((controller_callback*)self)->browser;
    browser_retain(browser);
    if (!browser->config.parent) {
        if (controller) { ICoreWebView2Controller_Close(controller); }
        browser_release(browser);
        return S_OK;
    }

    if (SUCCEEDED(result)) {
        result = controller ? browser_configure(browser, controller) : E_UNEXPECTED;
    }
    if (SUCCEEDED(result) && browser->calls_directory) {
        result = browser_calls_install(browser);
        if (SUCCEEDED(result)) {
            browser_release(browser);
            return S_OK;
        }
    }

    browser_finish_initialization(browser, result);
    browser_release(browser);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(controller_callback, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
    controller_completed)

BROWSER_CALLBACK(environment_callback, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
    0x4e8a3389, 0xc9d8, 0x4bd2, { 0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d })

static HRESULT STDMETHODCALLTYPE environment_completed(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* self,
        HRESULT result, ICoreWebView2Environment* environment) {
    occupation_browser* browser = ((environment_callback*)self)->browser;
    ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* handler;
    if (!browser->config.parent) {
        return S_OK;
    }

    browser_retain(browser);
    if (SUCCEEDED(result) && !environment) {
        result = E_UNEXPECTED;
    }
    if (SUCCEEDED(result)) {
        if (browser->allows) {
            browser->environment = environment;
            ICoreWebView2Environment_AddRef(environment);
        }
        handler = controller_callback_create(browser);
        if (handler) {
            result = ICoreWebView2Environment_CreateCoreWebView2Controller(environment, browser->config.parent, handler);
            ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_Release(handler);
        } else {
            result = E_OUTOFMEMORY;
        }
    }
    if (FAILED(result)) {
        browser->error = result;
        browser->state = OCCUPATION_BROWSER_FAILED;
        browser_report(browser);
    }

    browser_release(browser);

    return S_OK;
}

BROWSER_CALLBACK_FACTORY(environment_callback, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
    environment_completed)

HRESULT browser_start(occupation_browser* browser) {
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* handler = environment_callback_create(browser);
    HRESULT result;
    if (!handler) {
        return E_OUTOFMEMORY;
    }

    result = CreateCoreWebView2EnvironmentWithOptions(NULL, browser->profile, NULL, handler);
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_Release(handler);

    return result;
}
