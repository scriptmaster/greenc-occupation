/*
 ** calls_smoke_win32.c - 3 functions.
 ** calls_smoke_status - Track secure Calls startup.
 ** calls_smoke_capture - Save the rendered viewport.
 ** wmain - Exercise real bundled assets and the native JSON session receiver.
 ** See also: browser_win32.h, browser_calls_win32.c.
 */

#include "../browser_win32.h"
#include <objbase.h>
#include <stdio.h>
#include <wchar.h>

typedef struct {
    bool ready, saved;
    HRESULT result;
    const wchar_t* output;
} calls_smoke;

static void calls_smoke_status(void* context, const occupation_browser_status* status) {
    calls_smoke* test = context;
    if (status->state == OCCUPATION_BROWSER_FAILED) {
        test->result = status->error;
    } else if (status->state == OCCUPATION_BROWSER_READY && status->address &&
        wcscmp(status->address, L"https://occupation-calls.test/index.html") == 0) {
        test->ready = true;
    }
}

static void calls_smoke_capture(void* context, HRESULT result, const void* png, size_t length) {
    calls_smoke* test = context;
    FILE* file = NULL;
    test->result = result;
    if (FAILED(result) || !png || !length || _wfopen_s(&file, test->output, L"wb") != 0) {
        if (SUCCEEDED(result)) { test->result = E_FAIL; }
        return;
    }

    test->saved = fwrite(png, 1, length, file) == length;
    if (fclose(file) != 0 || !test->saved) {
        test->result = E_FAIL;
    }
}

int wmain(int argc, wchar_t** argv) {
    static const wchar_t fixture[] =
        L"Object.defineProperty(globalThis, 'occupationCallConfig', {value:{managed:true,"
        L"api:'https://occupation-calls.test/api/',signal:'wss://occupation-calls.test/signal',stun:''}});"
        L"window.fetch = async (url, options) => {"
        L"if (options.headers.Authorization !== 'Bearer calls-browser-fixture' || !isSecureContext ||"
        L"!globalThis.RTCPeerConnection || !navigator.mediaDevices?.getUserMedia ||"
        L"!navigator.mediaDevices?.getDisplayMedia) return new Response('', {status:401});"
        L"document.documentElement.style.setProperty('--surface', '#23c4a7');"
        L"return Response.json({rooms:[], lobby:[], invitations:[]});};";
    static const wchar_t session[] =
        L"{\"session\":{\"id\":\"00000000000000000000000000000001\",\"username\":\"fixture\","
        L"\"displayName\":\"Calls fixture\",\"email\":\"fixture@example.test\",\"isAdmin\":true,"
        L"\"accessToken\":\"calls-browser-fixture\"},\"resume\":null}";
    calls_smoke test = {0};
    const RECT bounds = {0, 0, 1854, 981};
    HWND window;
    occupation_browser* view;
    ULONGLONG deadline, capture_at = 0;
    bool capturing = false;
    MSG message;
    if (argc != 4 && (argc != 5 || wcscmp(argv[4], L"--signed-out") != 0)) {
        fwprintf(stderr, L"Usage: calls-smoke CALLS_ASSETS PROFILE_DIRECTORY PNG_PATH [--signed-out]\n");
        return 2;
    }

    test.output = argv[3];
    test.result = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(test.result)) {
        return 2;
    }

    window = CreateWindowExW(0, L"STATIC", L"Calls fixture", WS_POPUP,
        0, 0, bounds.right, bounds.bottom, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!window) {
        CoUninitialize();
        return 2;
    }

    const occupation_browser_config config = {window, argv[2], NULL, &test, calls_smoke_status, NULL};
    view = occupation_browser_calls_create(&config, argv[1], fixture, &test.result);
    occupation_browser_layout(view, bounds, true);
    if (occupation_browser_navigate(view, L"https://example.test/") ||
        occupation_browser_show_html(view, L"<p>Untrusted test HTML</p>")) {
        test.result = E_ACCESSDENIED;
    }

    deadline = GetTickCount64() + 22000;
    while (view && SUCCEEDED(test.result) && !test.saved && GetTickCount64() < deadline) {
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (test.ready && !capture_at) {
            HRESULT accepted = occupation_browser_calls_post_session(view, argc == 4 ? session : L"{\"session\":null,\"resume\":null}");
            if (SUCCEEDED(accepted)) {
                capture_at = GetTickCount64() + 1400;
            } else if (accepted != E_PENDING) {
                test.result = accepted;
            }
        } else if (capture_at && !capturing && GetTickCount64() >= capture_at) {
            capturing = true;
            test.result = occupation_browser_capture_png(view, &test, calls_smoke_capture);
        }

        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }

    occupation_browser_destroy(view);
    DestroyWindow(window);
    CoUninitialize();
    if (!test.saved || FAILED(test.result)) {
        fwprintf(stderr, L"Calls fixture failed (HRESULT 0x%08lx, page ready %ls).\n",
            (ULONG)test.result, test.ready ? L"yes" : L"no");
        return 1;
    }

    puts("Native Calls assets loaded and the restricted page accepted the JSON session.");

    return 0;
}
