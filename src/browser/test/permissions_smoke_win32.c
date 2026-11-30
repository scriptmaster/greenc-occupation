/*
 ** permissions_smoke_win32.c - 4 functions.
 ** permission_status - Track readiness of an isolated fixture profile.
 ** channel_allows - Accept only the fixture's synthetic HTTPS target.
 ** passwords_cleared - Record successful empty-profile password cleanup.
 ** wmain - Verify the restricted channel and selected-profile operation.
 ** See also: browser_win32.h, browser_restricted_win32.c.
 */

#include "../browser_win32.h"
#include <objbase.h>
#include <stdio.h>
#include <wchar.h>

typedef struct smoke_permission {
    bool ready, completed;
    HRESULT result;
    size_t approved_checks;
} smoke_permission;

static void permission_status(void* context, const occupation_browser_status* status) {
    smoke_permission* test = context;
    if (status->state == OCCUPATION_BROWSER_FAILED) {
        test->result = status->error;
    } else if (status->state == OCCUPATION_BROWSER_READY) {
        test->ready = true;
    }
}

static bool channel_allows(void* context, const wchar_t* address) {
    smoke_permission* test = context;
    ++test->approved_checks;

    return wcscmp(address, L"https://allowed-channel.test/") == 0;
}

static void passwords_cleared(void* context, HRESULT status) {
    smoke_permission* test = context;
    test->completed = true;
    test->result = status;
}

int wmain(int argc, wchar_t** argv) {
    smoke_permission browser = {0}, channel = {0};
    occupation_browser* normal = NULL;
    occupation_browser* restricted = NULL;
    HWND window;
    MSG msg;
    ULONGLONG deadline;
    HRESULT result;
    bool clearing = false;
    if (argc != 3) {
        fwprintf(stderr, L"Usage: permissions-smoke BROWSER_PROFILE CHANNEL_PROFILE\n");
        return 2;
    }

    result = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(result)) {
        return 2;
    }

    window = CreateWindowExW(0, L"STATIC", L"Native browser policy fixture", WS_POPUP,
        0, 0, 640, 480, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!window) {
        CoUninitialize();
        return 2;
    }

    occupation_browser_config config = {window, argv[1], NULL, &browser, permission_status, NULL};
    normal = occupation_browser_create(&config, &browser.result);
    if (normal) {
        config.profile_directory = argv[2];
        config.context = &channel;
        restricted = occupation_browser_create_restricted(&config, channel_allows, &channel.result);
    }

    deadline = GetTickCount64() + 20000;
    while (restricted && SUCCEEDED(channel.result) && SUCCEEDED(browser.result) && !browser.completed &&
        GetTickCount64() < deadline) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (browser.ready && channel.ready && !clearing) {
            if (occupation_browser_navigate(restricted, L"http://allowed-channel.test/") ||
                occupation_browser_navigate(restricted, L"https://blocked-channel.test/") ||
                channel.approved_checks != 1 || occupation_browser_show_html(restricted, L"<p>blocked</p>") ||
                occupation_browser_clear_passwords(restricted, &channel, passwords_cleared) != E_INVALIDARG) {
                channel.result = E_ACCESSDENIED;
            } else {
                clearing = true;
                HRESULT started = occupation_browser_clear_passwords(normal, &browser, passwords_cleared);
                if (FAILED(started)) { browser.result = started; }
            }
        }

        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }

    occupation_browser_destroy(restricted);
    occupation_browser_destroy(normal);
    DestroyWindow(window);
    CoUninitialize();
    if (!browser.completed || FAILED(browser.result) || FAILED(channel.result)) {
        fwprintf(stderr, L"Browser permissions fixture failed (browser 0x%08lx, channel 0x%08lx, ready %d/%d).\n",
            (ULONG)browser.result, (ULONG)channel.result, browser.ready, channel.ready);
        return 1;
    }

    puts("Restricted channel rejected plaintext and unlisted targets; empty ordinary profile password clear completed.");

    return 0;
}
