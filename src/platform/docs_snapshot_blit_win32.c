/*
 ** docs_snapshot_blit_win32.c - 1 function.
 ** occ_docs_snapshot_subpixel - Copy a DIB at the notes pane's fractional origin.
 ** See also: docs_snapshot_win32.c, docs_timesheet_view_win32.c.
 */
#include "docs_internal_win32.h"
#include <stdlib.h>

bool occ_docs_snapshot_subpixel(occ_docs* docs, occ_canvas* c, occ_rect area) {
    i32 width = area.right - area.left, height = area.bottom - area.top;
    if (!docs->snapshot_pixels || width != docs->snapshot_width || height != docs->snapshot_height) {
        return false;
    }

    size_t pitch = (size_t)width * 4;
    u8* output = malloc(pitch * ((size_t)height + 1));
    if (!output) {
        return false;
    }

    // The gallery's DIP origin lies between raster rows. Keep the photo itself
    // unscaled and blend the neighboring rows once instead of snapping it down.
    COLORREF surface = c->colors.surface;
    u8 background[] = {GetBValue(surface), GetGValue(surface), GetRValue(surface)};
    const u8* input = docs->snapshot_pixels;
    const i32 next_weight = 74;
    for (i32 y = -1; y < height; ++y) {
        const u8* before = y < 0 ? NULL : input + (size_t)y * pitch;
        const u8* next = y + 1 >= height ? NULL : input + (size_t)(y + 1) * pitch;
        u8* line = output + (size_t)(y + 1) * pitch;
        for (size_t x = 0; x < pitch; x += 4) {
            for (size_t channel = 0; channel < 3; ++channel) {
                i32 a = before ? before[x + channel] : background[channel];
                i32 b = next ? next[x + channel] : background[channel];
                i32 mixed = ((255 - next_weight) * a + 254) / 255 + (next_weight * b + 127) / 255;
                line[x + channel] = (u8)(a == b ? a : mixed > 255 ? 255 : mixed);
            }

            line[x + 3] = 0;
        }
    }

    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height - 1;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    bool painted = SetDIBitsToDevice(c->dc, area.left, area.top - 1, (DWORD)width, (DWORD)height + 1,
        0, 0, 0, (UINT)height + 1, output, &info, DIB_RGB_COLORS) != 0;
    SecureZeroMemory(output, pitch * ((size_t)height + 1));
    free(output);
    return painted;
}
