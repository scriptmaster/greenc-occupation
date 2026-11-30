/*
 ** docs_editor_layout_win32.c - 1 function.
 ** occ_docs_edit_layout - Size the child editor inside the painted field.
 ** See also: docs_internal_win32.h, docs_editor_win32.c.
 */
#include "docs_internal_win32.h"
#include <string.h>

void occ_docs_edit_layout(occ_docs* docs, occ_canvas* c, occ_rect area) {
    bool show_editor = docs->visible && area.right > area.left + 16 && area.bottom > area.top + 8;
    if (!show_editor) {
        if (IsWindowVisible(docs->editor)) {
            ShowWindow(docs->editor, SW_HIDE);
        }

        return;
    }

    COLORREF background = docs->empty && !docs->read_only ? c->colors.panel : c->colors.surface;
    if (!docs->edit_brush || docs->edit_background != background || docs->edit_text != c->colors.text) {
        HBRUSH next = CreateSolidBrush(background);
        if (next) {
            if (docs->edit_brush) {
                DeleteObject(docs->edit_brush);
            }

            docs->edit_brush = next;
            docs->edit_background = background;
            docs->edit_text = c->colors.text;
            InvalidateRect(docs->editor, NULL, TRUE);
        }
    }
    if (docs->font_size != c->body_size) {
        HFONT font = CreateFontW(-c->body_size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        if (font) {
            SendMessageW(docs->editor, WM_SETFONT, (WPARAM)font, TRUE);
            if (docs->font) {
                DeleteObject(docs->font);
            }

            docs->font = font;
            docs->font_size = c->body_size;
        }
    }

    occ_rect inset = OCC_RECT(area.left + 9, area.top + 5, area.right - 9, area.bottom - 5);
    if (!IsWindowVisible(docs->editor) || memcmp(&inset, &docs->edit_area, sizeof(inset)) != 0) {
        docs->edit_area = inset;
        SetWindowPos(docs->editor, NULL, inset.left, inset.top, inset.right - inset.left, inset.bottom - inset.top,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}
