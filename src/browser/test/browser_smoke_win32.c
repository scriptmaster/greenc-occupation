/*
 ** browser_smoke_win32.c - 5 functions.
 ** smoke_status_changed - Track a rendered tab or a runtime failure.
 ** smoke_popup_requested - Verify popup routing back to the in-app owner.
 ** smoke_png_captured - Save a real WebView2 capture for pixel verification.
 ** smoke_advance - Verify that page navigation and history work across tabs.
 ** wmain - Run an isolated native WebView2 smoke test with one shared profile.
 ** See also: browser_win32.h.
 */

#include "../browser_win32.h"
#include <objbase.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef struct browser_smoke {
    occupation_browser* first;
    occupation_browser* second;
    wchar_t address[256];
    wchar_t second_address[256];
    wchar_t next[256];
    HRESULT failure;
    bool back;
    bool forward;
    bool second_ready;
    bool popup;
    bool first_title;
    bool png_saved;
    const wchar_t* output;
    ULONGLONG capture_after;
    UINT phase;
} browser_smoke;

typedef struct smoke_tab {
    browser_smoke* test;
    bool second;
} smoke_tab;

static void smoke_status_changed(void* context, const occupation_browser_status* status) {
    smoke_tab* tab = context;
    browser_smoke* test = tab->test;
    if (status->state == OCCUPATION_BROWSER_FAILED) {
        test->failure = status->error;
        return;
    }
    if (status->state != OCCUPATION_BROWSER_READY) {
        return;
    }

    if (tab->second) {
        wcsncpy_s(test->second_address, _countof(test->second_address), status->address, _TRUNCATE);
        test->second_ready = true;
    } else {
        wcsncpy_s(test->address, _countof(test->address), status->address, _TRUNCATE);
        test->back = status->can_go_back;
        test->forward = status->can_go_forward;
        if (status->title && wcscmp(status->title, L"First tab") == 0) {
            test->first_title = true;
        }
    }
}

static void smoke_popup_requested(void* context, const occupation_browser_popup* popup) {
    smoke_tab* tab = context;
    if (!tab->second && wcsstr(popup->address, L"/popup.html") && !popup->user_initiated &&
        popup->width && popup->height) {
        tab->test->popup = true;
    }
}

static void smoke_png_captured(void* context, HRESULT status, const void* png, size_t length) {
    static const BYTE magic[] = { 0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a };
    browser_smoke* test = context;
    FILE* file = NULL;
    if (FAILED(status) || length <= sizeof(magic) || !png || memcmp(png, magic, sizeof(magic)) ||
        _wfopen_s(&file, test->output, L"wb") != 0) {
        test->failure = FAILED(status) ? status : E_FAIL;
        return;
    }

    test->png_saved = fwrite(png, 1, length, file) == length;
    if (fclose(file) != 0 || !test->png_saved) {
        test->failure = E_FAIL;
    }
}

static bool smoke_advance(browser_smoke* test) {
    if (test->phase == 0 && test->popup && test->first_title && test->second_ready &&
        wcsstr(test->second_address, L"/other.html")) {
        test->phase = 1;
        if (!occupation_browser_navigate(test->first, test->next)) {
            test->failure = E_FAIL;
        }
    } else if (test->phase == 1 && test->back && wcsstr(test->address, L"/two.html")) {
        test->phase = 2;
        if (!occupation_browser_back(test->first)) {
            test->failure = E_FAIL;
        }
    } else if (test->phase == 2 && test->forward && wcsstr(test->address, L"/one.html")) {
        test->phase = 3;
        if (!occupation_browser_forward(test->first)) {
            test->failure = E_FAIL;
        }
    } else if (test->phase == 3 && test->back && wcsstr(test->address, L"/two.html")) {
        if (!occupation_browser_reload(test->first)) {
            test->failure = E_FAIL;
        }
        test->capture_after = GetTickCount64() + 350;
        test->phase = 4;
    } else if (test->phase == 4 && GetTickCount64() >= test->capture_after) {
        if (!occupation_browser_navigate(test->first, L"about:blank")) {
            test->failure = E_FAIL;
        }
        test->phase = 5;
    } else if (test->phase == 5 && wcscmp(test->address, L"about:blank") == 0) {
        if (!occupation_browser_show_html(test->first,
                L"<html style=\"background:#23c4a7\"><body><h1 id=\"fixture\">Occupation smoke test</h1></body></html>")) {
            test->failure = E_FAIL;
        }
        test->capture_after = GetTickCount64() + 750;
        test->phase = 6;
    } else if (test->phase == 6 && GetTickCount64() >= test->capture_after) {
        test->failure = occupation_browser_capture_png(test->first, test, smoke_png_captured);
        test->phase = 7;
    }

    return test->png_saved && SUCCEEDED(test->failure);
}

int wmain(int argc, wchar_t** argv) {
    browser_smoke test = {0};
    smoke_tab tabs[] = {{ &test, false }, { &test, true }};
    wchar_t first_url[256];
    wchar_t second_url[256];
    const RECT child_bounds = { 0, 0, 1920, 958 };
    HWND window;
    occupation_browser_config config;
    MSG message;
    ULONGLONG deadline;
    bool passed = false;
    HRESULT error;
    if (argc != 4 || swprintf(first_url, _countof(first_url), L"%ls/one.html", argv[2]) < 0 ||
        swprintf(second_url, _countof(second_url), L"%ls/other.html", argv[2]) < 0 ||
        swprintf(test.next, _countof(test.next), L"%ls/two.html", argv[2]) < 0) {
        fwprintf(stderr, L"Usage: browser-smoke PROFILE_DIRECTORY HTTP_ORIGIN PNG_PATH\n");
        return 2;
    }

    error = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(error)) {
        return 2;
    }

    window = CreateWindowExW(0, L"STATIC", L"Occupation browser fixture", WS_POPUP,
        0, 0, child_bounds.right, child_bounds.bottom, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!window) {
        CoUninitialize();
        return 2;
    }

    config = (occupation_browser_config) {
        window, argv[1], first_url, &tabs[0], smoke_status_changed, smoke_popup_requested
    };
    test.output = argv[3];
    test.first = occupation_browser_create(&config, &test.failure);
    if (test.first) {
        config.initial_address = second_url;
        config.context = &tabs[1];
        test.second = occupation_browser_create(&config, &test.failure);
    }

    if (test.second) {
        occupation_browser_layout(test.first, child_bounds, true);
        occupation_browser_layout(test.second, child_bounds, false);
        deadline = GetTickCount64() + 25000;
        if (occupation_browser_navigate(test.first, L"file:///C:/Windows/win.ini")) {
            test.failure = E_ACCESSDENIED;
        }
        while (SUCCEEDED(test.failure) && GetTickCount64() < deadline) {
            while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            if (smoke_advance(&test)) {
                passed = true;
                break;
            }

            MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
        }
    }

    occupation_browser_destroy(test.second);
    occupation_browser_destroy(test.first);
    DestroyWindow(window);
    CoUninitialize();
    if (!passed) {
        fwprintf(stderr, L"Browser smoke failed (HRESULT 0x%08lx, phase %lu, source %ls, second %ls, popup %ls).\n",
            (ULONG)test.failure, (ULONG)test.phase, test.address, test.second_address, test.popup ? L"yes" : L"no");
        return 1;
    }

    puts("Native WebView2 passed shared profile, two controllers, popup containment, non-web URL rejection, history, reload and PNG capture.");

    return 0;
}
