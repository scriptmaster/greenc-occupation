/*
 ** screenshot_win32.c - 4 functions.
 ** occ_surface - Render into an owned 32-bit DIB and expose its borrowed pixels.
 ** occ_write_block - Write a complete file block.
 ** occ_capture_bmp - Save a lossless screenshot of the application renderer.
 ** occ_write_bmp - Store a top-down image in Windows bitmap format.
 ** See also: desktop_win32.h, workspace_scene_win32.c.
 */
#include "capture_live_win32.h"

HBITMAP occ_surface(occ_desktop* s, i32 width, i32 height, void** pixels) {
    if (width < 300 || height < 200 || width > 16384 || height > 16384) {
        return NULL;
    }

    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) { return NULL; }

    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, pixels, NULL, 0);
    if (bitmap) {
        HGDIOBJ old = SelectObject(dc, bitmap);
        const i32 sizes[] = {28, 32, 38};
        const i32 fonts[] = {12, 14, 16};
        occ_canvas canvas = {dc, width, height, fonts[s->font], sizes[s->control], s->dark, s->fixture,
            s->fixture || s->online, occ_colors(s->dark), s->regions, 0,
            sizeof(s->regions) / sizeof(s->regions[0])};
        occ_scene(s, &canvas);
        s->region_count = canvas.hit_count;
        GdiFlush();
        SelectObject(dc, old);
    }

    DeleteDC(dc);
    return bitmap;
}

static bool occ_write_block(HANDLE file, const void* bytes, DWORD size) {
    DWORD actual = 0;
    return WriteFile(file, bytes, size, &actual, NULL) && actual == size;
}

bool occ_capture_bmp(occ_desktop* state, const wchar_t* path, i32 width, i32 height) {
    void* pixels = NULL;
    HBITMAP bitmap = occ_surface(state, width, height, &pixels);
    if (!bitmap) { return false; }
    bool ok = occ_write_bmp(path, width, height, pixels);
    DeleteObject(bitmap);
    return ok;
}

bool occ_write_bmp(const wchar_t* path, i32 width, i32 height, const void* pixels) {
    BITMAPINFOHEADER info = {0};
    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = -height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biSizeImage = (DWORD)width * (DWORD)height * 4;
    BITMAPFILEHEADER header = {0};
    header.bfType = 0x4d42;
    header.bfOffBits = sizeof(header) + sizeof(info);
    header.bfSize = header.bfOffBits + info.biSizeImage;
    HANDLE output = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    bool ok = output != INVALID_HANDLE_VALUE;
    if (ok) {
        ok = occ_write_block(output, &header, sizeof(header)) &&
            occ_write_block(output, &info, sizeof(info)) && occ_write_block(output, pixels, info.biSizeImage);
        CloseHandle(output);
        if (!ok) { DeleteFileW(path); }
    }

    return ok;
}
