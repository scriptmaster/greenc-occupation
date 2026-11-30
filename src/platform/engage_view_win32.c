/*
 ** engage_view_win32.c - 1 function.
 ** occ_draw_engage - Draw the channels available in the native workspace.
 ** See also: workspace_win32.h.
 */
#include "workspace_win32.h"

void occ_draw_engage(occ_canvas* c, size_t channel) {
    const wchar_t* channels[] = {L"Email", L"WhatsApp", L"LinkedIn", L"Instagram", L"System"};
    occ_palette p = c->colors;
    occ_panel(c, OCC_RECT(33, 99, c->width - 33, c->height - 33), p.surface, p.border, 12);
    for (size_t index = 0; index < 5; ++index) {
        i32 x = 33 + (i32)index * 100;
        occ_rect tab = OCC_RECT(x, 66, x + 96, 100);
        occ_tab(c, tab, channels[index], index == channel, p.text, p.panel, index == channel);
        occ_hit(c, tab, OCC_ACTION_ENGAGE, index);
    }

    if (channel == 0) { return; }
    occ_text(c, OCC_RECT(46, 112, c->width - 46, 149), channel == 4 ? L"Reminders" : channels[channel], p.text,
        c->body_size + 12, FW_SEMIBOLD, DT_LEFT);
    if (channel != 4) {
        occ_text(c, OCC_RECT(46, 156, c->width - 46, 195),
            L"Connect to a workspace that enables this channel.",
            p.muted, c->body_size, FW_NORMAL, DT_LEFT);
    }
}
