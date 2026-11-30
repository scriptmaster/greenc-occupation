/*
 ** docs_snapshot_win32.c - 5 functions.
 ** decode_bitmap - Convert a bounded native Windows image into a DIB.
 ** decode_preview - Decode the base64 attachment with Windows Imaging Component.
 ** occ_docs_snapshot_select - Load and display an encrypted day attachment.
 ** occ_docs_snapshot_preview - Fit a previously decoded picture in the available area.
 ** occ_docs_snapshot_draw - Draw the chronological frame list and preview.
 ** See also: docs_snapshot_ledger_win32.c, docs_timesheet_view_win32.c.
 */
#define COBJMACROS
#include "docs_internal_win32.h"
#include <objbase.h>
#include <wincodec.h>
#include <wincrypt.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static HBITMAP decode_bitmap(occ_docs* docs, IWICImagingFactory* factory, BYTE* image, DWORD size) {
    static const GUID bgr = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0e}};
    IWICStream* stream = NULL;
    IWICBitmapDecoder* decoder = NULL;
    IWICBitmapFrameDecode* frame = NULL;
    IWICFormatConverter* converter = NULL;
    HBITMAP bitmap = NULL;
    UINT width = 0, height = 0;

    if (SUCCEEDED(IWICImagingFactory_CreateStream(factory, &stream)) &&
        SUCCEEDED(IWICStream_InitializeFromMemory(stream, image, size)) &&
        SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(factory, (IStream*)stream, NULL,
                                                            WICDecodeMetadataCacheOnDemand, &decoder)) &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(decoder, 0, &frame)) &&
        SUCCEEDED(IWICBitmapFrameDecode_GetSize(frame, &width, &height)) && width && height &&
        width <= 4096 && height <= 4096 && (u64)width * height <= 4194304 &&
        SUCCEEDED(IWICImagingFactory_CreateFormatConverter(factory, &converter)) &&
        SUCCEEDED(IWICFormatConverter_Initialize(converter, (IWICBitmapSource*)frame, &bgr,
                                               WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom))) {
        BITMAPINFO info = {0};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = (i32)width;
        info.bmiHeader.biHeight = -(i32)height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* pixels = NULL;
        bitmap = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
        if (bitmap) {
            if (FAILED(IWICFormatConverter_CopyPixels(converter, NULL, width * 4, width * height * 4, pixels))) {
                DeleteObject(bitmap);
                bitmap = NULL;
            } else {
                docs->snapshot_width = (i32)width;
                docs->snapshot_height = (i32)height;
                docs->snapshot_pixels = pixels;
            }
        }
    }

    if (converter) { IWICFormatConverter_Release(converter); }
    if (frame) { IWICBitmapFrameDecode_Release(frame); }
    if (decoder) { IWICBitmapDecoder_Release(decoder); }
    if (stream) { IWICStream_Release(stream); }

    return bitmap;
}

static HBITMAP decode_preview(occ_docs* docs, const char* base64, DWORD length) {
    static const GUID factory_class = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
    static const GUID factory_id = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
    const DWORD format = CRYPT_STRING_BASE64 | CRYPT_STRING_STRICT;
    DWORD size = 0;
    if (!length || !CryptStringToBinaryA(base64, length, format, NULL, &size, NULL, NULL) ||
        !size || size > 4 * 1024 * 1024) {
        return NULL;
    }

    DWORD allocated = size;
    BYTE* bytes = malloc(allocated);
    if (!bytes) {
        return NULL;
    }

    IWICImagingFactory* factory = NULL;
    HBITMAP bitmap = NULL;
    if (CryptStringToBinaryA(base64, length, format, bytes, &size, NULL, NULL) &&
        SUCCEEDED(CoCreateInstance(&factory_class, NULL, CLSCTX_INPROC_SERVER, &factory_id, (void**)&factory))) {
        bitmap = decode_bitmap(docs, factory, bytes, size);
        IWICImagingFactory_Release(factory);
    }

    SecureZeroMemory(bytes, allocated);
    free(bytes);
    return bitmap;
}

void occ_docs_snapshot_select(occ_docs* docs, size_t index) {
    if (docs->snapshot) {
        DeleteObject(docs->snapshot);
        docs->snapshot = NULL;
    }

    docs->snapshot_width = docs->snapshot_height = 0;
    docs->snapshot_pixels = NULL;
    docs->frame_selected = SIZE_MAX;
    docs->snapshot_description[0] = 0;
    if (index >= docs->frame_count) {
        return;
    }

    docs->frame_selected = index;
    wcscpy(docs->snapshot_description, docs->frames[index].description);
    wchar_t path[OCC_DOCS_PATH];
    i32 count = swprintf(path, OCC_DOCS_PATH, L"%ls\\timesheet-%llu.image.secret", docs->snapshot_folder,
                         docs->frames[index].utc_ticks);
    if (count < 0 || count >= OCC_DOCS_PATH) {
        return;
    }

    size_t length = 0;
    char* base64 = occ_docs_read_secret(path, 8 * 1024 * 1024, &length);
    if (base64) {
        docs->snapshot = decode_preview(docs, base64, (DWORD)length);
        SecureZeroMemory(base64, length);
        free(base64);
    }
}

void occ_docs_snapshot_preview(occ_docs* docs, occ_canvas* c, occ_rect area) {
    i32 width = area.right - area.left, height = area.bottom - area.top;
    if (!docs->snapshot || width < 1 || height < 1) {
        return;
    }

    if ((i64)width * docs->snapshot_height < (i64)height * docs->snapshot_width) {
        height = (i32)((i64)width * docs->snapshot_height / docs->snapshot_width);
    } else {
        width = (i32)((i64)height * docs->snapshot_width / docs->snapshot_height);
    }
    if (width < 1 || height < 1) {
        return;
    }
    if (occ_docs_snapshot_subpixel(docs, c, OCC_RECT(area.left, area.top, area.left + width, area.top + height))) {
        return;
    }

    HDC source = CreateCompatibleDC(c->dc);
    if (source) {
        HGDIOBJ old = SelectObject(source, docs->snapshot);
        i32 mode = SetStretchBltMode(c->dc, HALFTONE);
        StretchBlt(c->dc, area.left, area.top, width, height, source, 0, 0,
                   docs->snapshot_width, docs->snapshot_height, SRCCOPY);
        if (mode) { SetStretchBltMode(c->dc, mode); }
        SelectObject(source, old);
        DeleteDC(source);
    }
}

void occ_docs_snapshot_draw(occ_docs* docs, occ_canvas* c, occ_rect list, i32 right, i32 heading_y) {
    docs->snapshot_list = list;
    memset(docs->snapshot_rows, 0, sizeof(docs->snapshot_rows));
    if (!docs->frame_count) {
        occ_text(c, OCC_RECT(list.left + 13, list.top + 7, list.right - 10, list.top + 36),
                 L"No snapshots for this date.", c->colors.muted, c->body_size, FW_NORMAL, DT_LEFT);
        return;
    }

    i32 y = list.top + 8;
    for (size_t index = docs->frame_scroll; index < docs->frame_count; ++index) {
        const occ_doc_frame* frame = &docs->frames[index];
        bool new_hour = index == docs->frame_scroll || wcscmp(docs->frames[index - 1].hour, frame->hour) != 0;
        if (y + 32 + (new_hour ? 27 : 0) >= list.bottom) {
            break;
        }
        if (new_hour) {
            occ_text(c, OCC_RECT(list.left + 13, y, list.right - 10, y + 27), frame->hour,
                     c->colors.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
            y += 27;
        }

        occ_rect row = OCC_RECT(list.left + 12, y, list.right - 7, y + 32);
        docs->snapshot_rows[index] = row;
        if (index == docs->frame_selected) {
            occ_panel(c, row, c->colors.panel, c->colors.border, 6);
        }

        row.left += 9;
        occ_text(c, row, frame->label, c->colors.text, c->body_size, FW_NORMAL, DT_LEFT);
        y += 32;
    }
    if (docs->snapshot) {
        i32 preview_right = right < 1325 ? right : 1325;
        i32 preview_bottom = list.bottom < list.top + 520 ? list.bottom : list.top + 520;
        occ_docs_snapshot_preview(docs, c, OCC_RECT(605, list.top, preview_right, preview_bottom));
    } else if (docs->frame_selected < docs->frame_count) {
        occ_text(c, OCC_RECT(605, heading_y + 25, right, heading_y + 51),
                 L"The saved image could not be opened.", c->colors.muted, c->body_size, FW_NORMAL, DT_LEFT);
    }
}
