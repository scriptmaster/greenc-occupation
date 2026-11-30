/*
 ** canvas_win32.c - 5 functions.
 ** occ_panel - Draw a rectangle with fill and optional rounded outline.
 ** occ_text - Draw a single line using the workspace's Windows font.
 ** occ_hit - Register an actionable rectangle in paint order.
 ** occ_button - Paint and register a button.
 ** occ_tab - Draw tab chrome and its title.
 ** See also: workspace_win32.h, theme_win32.c.
 */
#include "workspace_win32.h"

void occ_panel(occ_canvas* canvas, occ_rect area, COLORREF fill, COLORREF stroke, i32 radius) {
    if (area.right <= area.left || area.bottom <= area.top) {
        return;
    }

    HBRUSH brush = CreateSolidBrush(fill);
    if (!brush) {
        return;
    }

    if (!radius && stroke == CLR_INVALID) {
        RECT rect = {area.left, area.top, area.right, area.bottom};
        FillRect(canvas->dc, &rect, brush);
    } else {
        HPEN pen = stroke == CLR_INVALID ? GetStockObject(NULL_PEN) : CreatePen(PS_SOLID, 1, stroke);
        if (pen) {
            HGDIOBJ old_brush = SelectObject(canvas->dc, brush);
            HGDIOBJ old_pen = SelectObject(canvas->dc, pen);
            if (radius) {
                RoundRect(canvas->dc, area.left, area.top, area.right, area.bottom, 2 * radius, 2 * radius);
            } else {
                Rectangle(canvas->dc, area.left, area.top, area.right, area.bottom);
            }

            SelectObject(canvas->dc, old_pen);
            SelectObject(canvas->dc, old_brush);
            if (stroke != CLR_INVALID) {
                DeleteObject(pen);
            }
        }
    }

    DeleteObject(brush);
}

void occ_text(occ_canvas* canvas, occ_rect area, const wchar_t* value, COLORREF ink,
              i32 size, i32 weight, UINT alignment) {
    const wchar_t* face = weight == FW_SEMIBOLD ? L"Segoe UI Semibold" : L"Segoe UI";
    HFONT font = CreateFontW(-size, 0, 0, 0, weight == FW_SEMIBOLD ? FW_NORMAL : weight,
        FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    if (!value || !font) {
        if (font) { DeleteObject(font); }

        return;
    }

    HGDIOBJ old = SelectObject(canvas->dc, font);
    SetBkMode(canvas->dc, TRANSPARENT);
    SetTextColor(canvas->dc, ink);
    RECT text = {area.left, area.top, area.right, area.bottom};
    DrawTextW(canvas->dc, value, -1, &text,
        DT_END_ELLIPSIS | DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | alignment);
    SelectObject(canvas->dc, old);
    DeleteObject(font);
}

void occ_hit(occ_canvas* canvas, occ_rect area, u32 action, size_t item) {
    if (action && canvas->hit_count < canvas->hit_capacity) {
        canvas->hits[canvas->hit_count++] = (occ_region){area, action, item};
    }
}

void occ_button(occ_canvas* canvas, occ_rect area, const wchar_t* label,
                u32 action, size_t item, bool enabled, bool selected) {
    occ_palette p = canvas->colors;
    COLORREF fill = selected ? p.accent[OCC_BROWSER] : p.surface;
    COLORREF ink = selected ? p.ink[OCC_BROWSER] : enabled ? p.text : p.muted;
    COLORREF stroke = selected ? p.focus : p.border;
    if (!enabled && !selected) {
        // Dim the control as a group against the surface it actually rests on.
        COLORREF backdrop = GetPixel(canvas->dc, area.left + (area.right - area.left) / 2,
                                     area.top + (area.bottom - area.top) / 2);
        if (backdrop == CLR_INVALID) {
            backdrop = p.surface;
        }

        COLORREF colors[] = {p.surface, p.border, p.text};
        for (size_t index = 0; index < sizeof(colors) / sizeof(*colors); ++index) {
            COLORREF color = colors[index];
            colors[index] = OCC_RGB((55 * GetRValue(color) + 45 * GetRValue(backdrop) + 50) / 100,
                                   (55 * GetGValue(color) + 45 * GetGValue(backdrop) + 50) / 100,
                                   (55 * GetBValue(color) + 45 * GetBValue(backdrop) + 50) / 100);
        }

        fill = colors[0];
        stroke = colors[1];
        ink = colors[2];
    }

    occ_panel(canvas, area, fill, stroke, 8);
    occ_text(canvas, area, label, ink, canvas->body_size, FW_NORMAL, DT_CENTER);
    if (enabled) {
        occ_hit(canvas, area, action, item);
    }
}

void occ_tab(occ_canvas* canvas, occ_rect area, const wchar_t* label,
             bool selected, COLORREF ink, COLORREF accent, bool strong) {
    occ_palette p = canvas->colors;
    if (selected) {
        i32 clip = SaveDC(canvas->dc);
        if (clip) {
            IntersectClipRect(canvas->dc, area.left, area.top, area.right, area.bottom);
        }

        occ_rect box = area;
        box.bottom += 4;
        occ_panel(canvas, box, p.surface, p.border, 8);
        occ_panel(canvas, OCC_RECT(area.left + 5, area.top + 3, area.right - 5, area.top + 5),
            accent, CLR_INVALID, 0);
        occ_panel(canvas, OCC_RECT(area.left + 1, area.bottom - 1, area.right - 1, area.bottom + 3),
            p.surface, CLR_INVALID, 0);
        if (clip) {
            RestoreDC(canvas->dc, clip);
        }
    }

    occ_text(canvas, area, label, ink, canvas->body_size, strong ? FW_SEMIBOLD : FW_NORMAL, DT_CENTER);
}
