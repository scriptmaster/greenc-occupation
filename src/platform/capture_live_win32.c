/*
 ** capture_live_win32.c - 5 functions.
 ** occ_capture_controller - Find the current WebView2 surface and its client bounds.
 ** occ_capture_composite - Decode actual captured web pixels into the native frame.
 ** occ_capture_web_complete - Save the composited frame and dispose image resources.
 ** occ_capture_active - Start a native screenshot with or without a web viewport.
 ** occ_capture_closed - Retire a capture after the browser suppresses outstanding callbacks.
 ** See also: screenshot_win32.c, capture_live_win32.h.
 */
#define COBJMACROS
#include "capture_live_win32.h"
#include <stdlib.h>
#include <wchar.h>
#include <wincodec.h>

struct occ_live_capture {
    occ_desktop* owner;
    occupation_browser* browser;
    HBITMAP bitmap;
    u8* pixels;
    i32 width, height;
    RECT viewport;
    wchar_t path[MAX_PATH];
};

static occupation_browser* occ_capture_controller(occ_desktop* s, RECT* area) {
    const i32 sizes[] = {28, 32, 38};
    i32 height = sizes[s->control];
    if (!GetClientRect(s->window, area)) { return NULL; }
    if (s->view == OCC_BROWSER && s->tab_count) {
        occ_browser_tab* tab = s->tabs[s->active_tab];
        *area = occ_browser_bounds(s, tab);
        return tab->address[0] ? tab->browser : NULL;
    }

    if (s->view == OCC_CALLS) {
        *area = (RECT){33, height + 34, area->right - 33, area->bottom - 33};
        return s->calls;
    }

    if (s->view == OCC_ENGAGE && s->engage >= 1 && s->engage <= 3) {
        *area = (RECT){46, 155, area->right - 46, area->bottom - 46};
        return s->chats[s->engage - 1].browser;
    }

    return NULL;
}

static bool occ_capture_composite(occ_live_capture* capture, const void* png, size_t length) {
    if (!png || !length || length > 64 * 1024 * 1024) { return false; }

    IWICImagingFactory* wic = NULL;
    IWICStream* stream = NULL;
    IWICBitmapDecoder* decoder = NULL;
    IWICBitmapFrameDecode* frame = NULL;
    IWICFormatConverter* converter = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
        &IID_IWICImagingFactory, (void**)&wic);
    if (SUCCEEDED(hr)) { hr = IWICImagingFactory_CreateStream(wic, &stream); }
    if (SUCCEEDED(hr)) { hr = IWICStream_InitializeFromMemory(stream, (BYTE*)png, (DWORD)length); }
    if (SUCCEEDED(hr)) {
        hr = IWICImagingFactory_CreateDecoderFromStream(wic, (IStream*)stream, NULL,
            WICDecodeMetadataCacheOnLoad, &decoder);
    }

    if (SUCCEEDED(hr)) { hr = IWICBitmapDecoder_GetFrame(decoder, 0, &frame); }
    UINT width = 0, height = 0;
    if (SUCCEEDED(hr)) { hr = IWICBitmapFrameDecode_GetSize(frame, &width, &height); }
    if (SUCCEEDED(hr) && (width != (UINT)(capture->viewport.right - capture->viewport.left) ||
        height != (UINT)(capture->viewport.bottom - capture->viewport.top) || !width || !height)) {
        hr = E_FAIL;
    }

    if (SUCCEEDED(hr)) { hr = IWICImagingFactory_CreateFormatConverter(wic, &converter); }
    if (SUCCEEDED(hr)) {
        hr = IWICFormatConverter_Initialize(converter, (IWICBitmapSource*)frame,
            &GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom);
    }

    if (SUCCEEDED(hr)) {
        UINT stride = (UINT)capture->width * 4;
        u8* target = capture->pixels + stride * (UINT)capture->viewport.top + 4u * (UINT)capture->viewport.left;
        hr = IWICFormatConverter_CopyPixels(converter, NULL, stride, stride * (height - 1) + 4 * width, target);
    }

    if (converter) { IWICFormatConverter_Release(converter); }
    if (frame) { IWICBitmapFrameDecode_Release(frame); }
    if (decoder) { IWICBitmapDecoder_Release(decoder); }
    if (stream) { IWICStream_Release(stream); }
    if (wic) { IWICImagingFactory_Release(wic); }
    return SUCCEEDED(hr);
}

static void occ_capture_web_complete(void* context, HRESULT status, const void* png, size_t length) {
    occ_live_capture* capture = context;
    occ_desktop* state = capture->owner;
    bool saved = SUCCEEDED(status) && occ_capture_composite(capture, png, length) &&
        occ_write_bmp(capture->path, capture->width, capture->height, capture->pixels);
    wcscpy(state->browser_notice, saved ? L"Workspace screenshot saved." : L"Could not capture the web viewport.");
    occ_capture_closed(state, capture->browser);
    InvalidateRect(state->window, NULL, FALSE);
}

bool occ_capture_active(occ_desktop* s, const wchar_t* path, i32 width, i32 height) {
    RECT viewport = {0};
    occupation_browser* web = occ_capture_controller(s, &viewport);
    if (!web) { return occ_capture_bmp(s, path, width, height); }
    if (s->capture || wcslen(path) >= MAX_PATH || viewport.left < 0 || viewport.top < 0 ||
        viewport.right > width || viewport.bottom > height ||
        viewport.left >= viewport.right || viewport.top >= viewport.bottom) {
        return false;
    }

    occ_live_capture* capture = calloc(1, sizeof(*capture));
    if (!capture) { return false; }
    void* pixels = NULL;
    capture->bitmap = occ_surface(s, width, height, &pixels);
    if (!capture->bitmap) { free(capture); return false; }
    capture->pixels = pixels;
    capture->owner = s;
    capture->browser = web;
    capture->width = width;
    capture->height = height;
    capture->viewport = viewport;
    wcscpy(capture->path, path);
    s->capture = capture;
    HRESULT result = occupation_browser_capture_png(web, capture, occ_capture_web_complete);
    if (FAILED(result)) {
        occ_capture_closed(s, web);
        return false;
    }

    return true;
}

void occ_capture_closed(occ_desktop* s, occupation_browser* closed) {
    occ_live_capture* capture = s->capture;
    if (capture && capture->browser == closed) {
        s->capture = NULL;
        DeleteObject(capture->bitmap);
        free(capture);
    }
}
