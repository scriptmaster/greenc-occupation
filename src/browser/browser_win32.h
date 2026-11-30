/*
 ** browser_win32.h - 14 declarations.
 ** occupation_browser_create - Start a browser in its parent's STA.
 ** occupation_browser_destroy - Close its controller and discard pending callbacks.
 ** occupation_browser_layout - Size the child using parent-client pixels.
 ** occupation_browser_navigate - Show an HTTP(S) address or a blank page.
 ** occupation_browser_back - Navigate one page backward when available.
 ** occupation_browser_forward - Navigate one page forward when available.
 ** occupation_browser_reload - Reload the current page.
 ** occupation_browser_show_html - Navigate to trusted app-supplied HTML.
 ** occupation_browser_capture_png - Capture the current viewport into PNG bytes.
 ** occupation_browser_calls_create - Open only the packaged Calls assets.
 ** occupation_browser_calls_execute - Run an app-owned session update in Calls.
 ** occupation_browser_calls_post_session - Post approved identity JSON to Calls.
 ** occupation_browser_clear_passwords - Clear saved passwords in the selected browser profile.
 ** occupation_browser_create_restricted - Open an isolated view limited by a current HTTPS grant.
 ** See also: browser_win32.c, browser_start_win32.c, browser_capture_win32.c.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

typedef struct occupation_browser occupation_browser;

typedef enum occupation_browser_state {
    OCCUPATION_BROWSER_INITIALIZING,
    OCCUPATION_BROWSER_READY,
    OCCUPATION_BROWSER_FAILED
} occupation_browser_state;

typedef struct occupation_browser_status {
    occupation_browser_state state;
    HRESULT error;
    const wchar_t* address;
    const wchar_t* title;
    bool can_go_back;
    bool can_go_forward;
} occupation_browser_status;

typedef struct occupation_browser_popup {
    const wchar_t* address;
    bool user_initiated;
    UINT width;
    UINT height;
} occupation_browser_popup;

typedef struct occupation_browser_config {
    HWND parent;
    const wchar_t* profile_directory;
    const wchar_t* initial_address;
    void* context;
    void (*status_changed)(void* context, const occupation_browser_status* status);
    void (*popup_requested)(void* context, const occupation_browser_popup* popup);
} occupation_browser_config;

/* The caller owns the browser and keeps its STA and parent alive until destroy.
   Each callback is synchronous and may destroy the browser. Its data is borrowed. */
occupation_browser* occupation_browser_create(const occupation_browser_config* config, HRESULT* error);
void occupation_browser_destroy(occupation_browser* browser);
void occupation_browser_layout(occupation_browser* browser, RECT bounds, bool visible);
bool occupation_browser_navigate(occupation_browser* browser, const wchar_t* address);
bool occupation_browser_back(occupation_browser* browser);
bool occupation_browser_forward(occupation_browser* browser);
bool occupation_browser_reload(occupation_browser* browser);
/* Create or navigate to about:blank before showing app-owned inline HTML. */
bool occupation_browser_show_html(occupation_browser* browser, const wchar_t* html);

/* Call after readiness and page rendering. On HRESULT failure to start, no
   completion is called. Destroy suppresses pending callbacks. PNG bytes are
   borrowed for the duration of a successful callback. */
HRESULT occupation_browser_capture_png(occupation_browser* browser, void* context,
    void (*completed)(void* context, HRESULT status, const void* png, size_t length));

/* Calls uses its own profile and local asset directory. Both scripts are trusted
   app code. Post session JSON only for approved identities and only after the
   document reports readiness. Use a null session to clear an old identity. */
occupation_browser* occupation_browser_calls_create(const occupation_browser_config* config,
    const wchar_t* assets_directory, const wchar_t* document_created_script, HRESULT* error);
HRESULT occupation_browser_calls_execute(occupation_browser* browser, const wchar_t* script);
HRESULT occupation_browser_calls_post_session(occupation_browser* browser, const wchar_t* json);
HRESULT occupation_browser_clear_passwords(occupation_browser* browser, void* context,
    void (*completed)(void* context, HRESULT status));

/* The authorizer is called with config.context on the UI STA. It must return
   false when the channel grant expires. The host destroys the view on revocation. */
occupation_browser* occupation_browser_create_restricted(const occupation_browser_config* config,
    bool (*allows)(void* context, const wchar_t* address), HRESULT* error);
