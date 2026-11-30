/*
 ** calls_view_win32.c - 5 functions.
 ** occ_calls_changed - Surface startup failures and update an available document.
 ** occ_calls_show - Open the bundled Calls page using a separate browser profile.
 ** occ_calls_visibility - Hide or resize the Calls child without leaving the room.
 ** occ_calls_update - Apply workspace appearance and current native identity.
 ** occ_calls_shutdown - Close Calls and relinquish its controller.
 ** See also: calls_session_win32.c, browser_win32.h, desktop_win32.h.
 */

#include "desktop_win32.h"
#include "capture_live_win32.h"
#include <wchar.h>

static void occ_calls_changed(void* context, const occupation_browser_status* status) {
    occ_desktop* state = context;
    if (status->state == OCCUPATION_BROWSER_FAILED) {
        swprintf(state->calls_notice, _countof(state->calls_notice), L"Calls could not start (0x%08lx).",
            (ULONG)status->error);
    } else if (status->state == OCCUPATION_BROWSER_READY) {
        state->calls_notice[0] = L'\0';
        occ_calls_update(state);
    }

    InvalidateRect(state->window, NULL, FALSE);
}

void occ_calls_show(occ_desktop* state) {
    static const wchar_t config_script[] =
        L"Object.defineProperty(globalThis, 'occupationCallConfig', {value:{managed:true,"
        L"api:'https://occupation.in.msheriff.com/occupation/api/',"
        L"signal:'wss://occupation.in.msheriff.com/occupation/signal',"
        L"stun:'stun:stun.l.google.com:19302'}});";
    wchar_t assets[MAX_PATH], profile[MAX_PATH];
    DWORD length;
    wchar_t* separator;
    HRESULT error;
    if (state->calls) {
        occ_calls_visibility(state);
        occ_calls_update(state);
        return;
    }
    if (state->fixture) {
        return;
    }

    length = GetModuleFileNameW(NULL, assets, _countof(assets));
    separator = length && length < _countof(assets) ? wcsrchr(assets, L'\\') : NULL;
    if (!separator || (_countof(assets) - (size_t)(separator - assets)) < _countof(L"\\calls") ||
        swprintf(profile, _countof(profile), L"%ls\\Calls", state->path) < 0) {
        wcscpy(state->calls_notice, L"Calls assets or profile path are unavailable.");
        return;
    }

    wcscpy(separator, L"\\calls");
    const occupation_browser_config config = { state->window, profile, NULL, state, occ_calls_changed, NULL };
    state->calls = occupation_browser_calls_create(&config, assets, config_script, &error);
    if (!state->calls) {
        swprintf(state->calls_notice, _countof(state->calls_notice), L"Calls could not start (0x%08lx).", (ULONG)error);
    } else {
        wcscpy(state->calls_notice, L"Loading call controls…");
    }

    occ_calls_visibility(state);
}

void occ_calls_visibility(occ_desktop* state) {
    static const i32 sizes[] = {28, 32, 38};
    RECT client;
    if (!state->calls || !GetClientRect(state->window, &client)) {
        return;
    }

    RECT bounds = { 33, sizes[state->control] + 34, client.right - 33, client.bottom - 33 };
    occupation_browser_layout(state->calls, bounds, state->view == OCC_CALLS);
}

void occ_calls_update(occ_desktop* state) {
    static const i32 heights[] = {28, 32, 38};
    static const i32 fonts[] = {12, 14, 16};
    wchar_t json[8192], appearance[320];
    if (!state->calls) {
        return;
    }

    if (occ_calls_session_json(state, json, _countof(json))) {
        occupation_browser_calls_post_session(state->calls, json);
        SecureZeroMemory(json, sizeof(json));
    }

    if (swprintf(appearance, _countof(appearance),
        L"document.documentElement.style.setProperty('--control-height','%dpx');"
        L"document.documentElement.style.fontSize='%dpx';document.documentElement.dataset.theme='%ls';",
        heights[state->control], fonts[state->font], state->dark ? L"dark" : L"light") > 0) {
        occupation_browser_calls_execute(state->calls, appearance);
    }
}

void occ_calls_shutdown(occ_desktop* state) {
    occ_capture_closed(state, state->calls);
    occupation_browser_destroy(state->calls);
    state->calls = NULL;
}
