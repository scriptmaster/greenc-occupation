/*
 ** theme_win32.c - 2 functions.
 ** occ_colors - Supply the light and dark workspace brushes.
 ** occ_wide - Convert bounded UTF-8 text for Win32 controls.
 ** See also: workspace_win32.h, canvas_win32.c.
 */
#include <string.h>
#include "workspace_win32.h"

#define COLOR(value) RGB(((value) >> 16) & 255, ((value) >> 8) & 255, (value) & 255)

occ_palette occ_colors(bool dark) {
    if (dark) {
        return (occ_palette) {
            COLOR(0x18191b), COLOR(0x222326), COLOR(0x2a2c30), COLOR(0x474a52),
            COLOR(0xf3f4f6), COLOR(0xb4bac5), COLOR(0x9db4ff), COLOR(0x303238),
            {COLOR(0x204637), COLOR(0x293d64), COLOR(0x49345f), COLOR(0x503d21),
             COLOR(0x21484d), COLOR(0x363e50), COLOR(0x303c59), COLOR(0x4d3040)},
            {COLOR(0xa1e5bf), COLOR(0xbacdff), COLOR(0xdbc1f7), COLOR(0xf7d59a),
             COLOR(0xa8e1e5), COLOR(0xd0daef), COLOR(0xc6d4ff), COLOR(0xf3c5d9)}
        };
    }

    return (occ_palette) {
        COLOR(0xf7f7f8), COLOR(0xffffff), COLOR(0xf1f2f4), COLOR(0xd5d8df),
        COLOR(0x202124), COLOR(0x555b65), COLOR(0x385ac2), COLOR(0xf9f9fa),
        {COLOR(0xe8f5ee), COLOR(0xebf1ff), COLOR(0xf2ecfb), COLOR(0xfff2db),
         COLOR(0xe4f4f5), COLOR(0xe9edf4), COLOR(0xedf0fa), COLOR(0xf7ebf0)},
        {COLOR(0x216344), COLOR(0x274e9d), COLOR(0x614193), COLOR(0x795000),
         COLOR(0x246268), COLOR(0x3d4c65), COLOR(0x374a75), COLOR(0x773e58)}
    };
}

void occ_wide(wchar_t* buffer, i32 capacity, const char* value) {
    if (capacity > 0) {
        buffer[0] = L'\0';
        if (value && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, buffer, capacity)) {
            size_t length = strlen(value);
            if (length > (size_t)capacity - 1) { length = (size_t)capacity - 1; }
            while (length && ((u8)value[length] & 0xc0u) == 0x80u) { --length; }
            i32 count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, (i32)length, buffer, capacity - 1);
            buffer[count] = L'\0';
        }
    }
}
