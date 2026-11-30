/*
 ** browser_capture_win32.c - 5 functions.
 ** capture_add_ref - Retain the capture callback while it is active.
 ** capture_release - Release the stream and callback resources.
 ** capture_query - Provide the public native snapshot completion interface.
 ** capture_completed - Deliver the rendered PNG to the app.
 ** occupation_browser_capture_png - Start capture for a ready browser.
 ** See also: browser_win32.h, browser_internal_win32.h.
 */

#include "browser_internal_win32.h"

typedef struct browser_capture {
    ICoreWebView2CapturePreviewCompletedHandler interface_value;
    volatile LONG references;
    occupation_browser* browser;
    IStream* stream;
    void* context;
    void (*completed)(void* context, HRESULT status, const void* png, size_t length);
} browser_capture;

static ULONG STDMETHODCALLTYPE capture_add_ref(ICoreWebView2CapturePreviewCompletedHandler* self) {
    return (ULONG)InterlockedIncrement(&((browser_capture*)self)->references);
}

static ULONG STDMETHODCALLTYPE capture_release(ICoreWebView2CapturePreviewCompletedHandler* self) {
    browser_capture* capture = (browser_capture*)self;
    LONG count = InterlockedDecrement(&capture->references);
    if (count == 0) {
        IStream_Release(capture->stream);
        browser_release(capture->browser);
        free(capture);
    }

    return (ULONG)count;
}

static HRESULT STDMETHODCALLTYPE capture_query(ICoreWebView2CapturePreviewCompletedHandler* self, REFIID id, void** out) {
    static const IID expected = { 0x697e05e9, 0x3d8f, 0x45fa, { 0x96, 0xf4, 0x8f, 0xfe, 0x1e, 0xde, 0xda, 0xf5 } };
    if (!out) {
        return E_POINTER;
    }
    *out = NULL;
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &expected)) {
        return E_NOINTERFACE;
    }

    *out = self;
    capture_add_ref(self);

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE capture_completed(ICoreWebView2CapturePreviewCompletedHandler* self, HRESULT status) {
    browser_capture* capture = (browser_capture*)self;
    STATSTG metadata = {0};
    HGLOBAL memory = NULL;
    const void* png = NULL;
    if (!capture->browser->config.parent) {
        return S_OK;
    }

    capture_add_ref(self);
    if (SUCCEEDED(status)) {
        status = IStream_Stat(capture->stream, &metadata, STATFLAG_NONAME);
    }
    if (SUCCEEDED(status) && metadata.cbSize.QuadPart > 64ULL * 1024 * 1024) {
        status = HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
    }
    if (SUCCEEDED(status) && metadata.cbSize.QuadPart == 0) {
        status = E_UNEXPECTED;
    }
    if (SUCCEEDED(status)) {
        status = GetHGlobalFromStream(capture->stream, &memory);
    }
    if (SUCCEEDED(status)) {
        png = GlobalLock(memory);
        if (!png) { status = E_OUTOFMEMORY; }
    }

    capture->completed(capture->context, status, png, png ? (size_t)metadata.cbSize.QuadPart : 0);
    if (png) { GlobalUnlock(memory); }
    capture_release(self);

    return S_OK;
}

HRESULT occupation_browser_capture_png(occupation_browser* browser, void* context,
        void (*completed)(void* context, HRESULT status, const void* png, size_t length)) {
    static ICoreWebView2CapturePreviewCompletedHandlerVtbl vtable = {
        capture_query, capture_add_ref, capture_release, capture_completed
    };
    browser_capture* capture;
    HRESULT result;
    if (!browser || !completed) {
        return E_INVALIDARG;
    }
    if (browser->state != OCCUPATION_BROWSER_READY || !browser->view) {
        return E_PENDING;
    }

    capture = calloc(1, sizeof(*capture));
    if (!capture) {
        return E_OUTOFMEMORY;
    }

    result = CreateStreamOnHGlobal(NULL, TRUE, &capture->stream);
    if (FAILED(result)) {
        free(capture);
        return result;
    }

    capture->interface_value.lpVtbl = &vtable;
    capture->references = 1;
    capture->browser = browser;
    capture->context = context;
    capture->completed = completed;
    browser_retain(browser);
    result = ICoreWebView2_CapturePreview(browser->view, COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG,
        capture->stream, &capture->interface_value);
    capture_release(&capture->interface_value);

    return result;
}
