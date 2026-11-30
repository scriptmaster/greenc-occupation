/*
 ** browser_internal_win32.h - 16 declarations.
 ** browser_retain - Keep state alive until an asynchronous callback finishes.
 ** browser_release - Drop an owner or callback reference.
 ** browser_report - Publish the source address, history and loading state.
 ** browser_http_address - Reject protocols that leave the embedded browser.
 ** browser_start - Request the WebView2 environment.
 ** browser_location_connect - Register navigation and history handlers.
 ** browser_popup_connect - Register popup and external URI handlers.
 ** browser_events_disconnect - Remove handlers before closing the controller.
 ** browser_configure - Configure the new WebView2 session.
 ** browser_close - Release partially or fully initialized WebView2 objects.
 ** browser_calls_url - Check the fixed local Calls document.
 ** browser_calls_connect - Isolate the Calls document and media permissions.
 ** browser_calls_install - Start asynchronous native Calls configuration.
 ** browser_finish_initialization - Deliver readiness or startup failure.
 ** browser_address_allowed - Apply the current controller's navigation policy.
 ** browser_restricted_connect - Install resource, download and permission controls.
 ** See also: browser_win32.h, browser_start_win32.c, browser_connection_win32.c.
 */

#pragma once

#define COBJMACROS
#include "browser_win32.h"
#include <WebView2.h>
#include <stdlib.h>
#include <wchar.h>

struct occupation_browser {
    volatile LONG references;
    occupation_browser_config config;
    occupation_browser_state state;
    HRESULT error;
    wchar_t* profile;
    wchar_t* pending_address;
    wchar_t* calls_directory;
    wchar_t* calls_script;
    bool (*allows)(void* context, const wchar_t* address);
    RECT bounds;
    bool visible;
    bool inline_requested;
    ICoreWebView2Controller* controller;
    ICoreWebView2* view;
    ICoreWebView2_18* external_urls;
    ICoreWebView2_4* downloads;
    ICoreWebView2Environment* environment;
    EventRegistrationToken source_token;
    EventRegistrationToken title_token;
    EventRegistrationToken history_token;
    EventRegistrationToken popup_token;
    EventRegistrationToken navigation_token;
    EventRegistrationToken external_token;
    EventRegistrationToken frame_token;
    EventRegistrationToken permission_token;
    EventRegistrationToken calls_ready_token;
    EventRegistrationToken resource_token;
    EventRegistrationToken download_token;
    bool source_connected;
    bool title_connected;
    bool history_connected;
    bool popup_connected;
    bool navigation_connected;
    bool external_connected;
    bool frame_connected;
    bool permission_connected;
    bool calls_ready_connected;
    bool calls_document_ready;
    bool resource_connected;
    bool download_connected;
};

void browser_retain(occupation_browser* browser);
void browser_release(occupation_browser* browser);
void browser_report(occupation_browser* browser);
bool browser_http_address(const wchar_t* address);
HRESULT browser_start(occupation_browser* browser);
HRESULT browser_location_connect(occupation_browser* browser);
HRESULT browser_popup_connect(occupation_browser* browser);
void browser_events_disconnect(occupation_browser* browser);
HRESULT browser_configure(occupation_browser* browser, ICoreWebView2Controller* controller);
void browser_close(occupation_browser* browser);
bool browser_calls_url(const wchar_t* address);
HRESULT browser_calls_connect(occupation_browser* browser);
HRESULT browser_calls_install(occupation_browser* browser);
void browser_finish_initialization(occupation_browser* browser, HRESULT result);
bool browser_address_allowed(const occupation_browser* browser, const wchar_t* address, bool allow_blank);
HRESULT browser_restricted_connect(occupation_browser* browser);
