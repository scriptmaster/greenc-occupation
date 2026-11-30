/*
 ** workspace_win32.h - 10 functions.
 ** occ_panel - Paint a bordered rounded rectangle.
 ** occ_text - Draw one clipped line of workspace text.
 ** occ_button - Paint and register a workspace button.
 ** occ_tab - Paint a selected or unselected tab.
 ** occ_hit - Register a rectangle for pointer input.
 ** occ_wide - Convert a UTF-8 model string for Windows rendering.
 ** occ_colors - Choose the workspace color palette.
 ** occ_draw_tasks - Draw the sprint board and its task rows.
 ** occ_draw_settings - Draw workspace settings and display controls.
 ** occ_draw_engage - Draw engagement channels and mail forms.
 ** See also: occupation.h, canvas_win32.c, workspace_win32.c.
 */
#pragma once
#include <windows.h>
#include "occupation.h"
#include "occupation_data.h"

#define OCC_RGB(r,g,b) RGB(r,g,b)
#define OCC_RECT(x,y,r,b) ((occ_rect){(x),(y),(r),(b)})

enum {
    OCC_ACTION_PAGE = 1, OCC_ACTION_TASK_VIEW, OCC_ACTION_TASK, OCC_ACTION_REFRESH,
    OCC_ACTION_NEW_TASK, OCC_ACTION_SIZE, OCC_ACTION_FONT, OCC_ACTION_THEME,
    OCC_ACTION_BACK, OCC_ACTION_CAPTURE, OCC_ACTION_BROWSER_TAB, OCC_ACTION_BROWSER_ADD,
    OCC_ACTION_BROWSER_CLOSE, OCC_ACTION_NAVIGATE, OCC_ACTION_BROWSER_BACK, OCC_ACTION_BROWSER_FORWARD,
    OCC_ACTION_ENGAGE, OCC_ACTION_GMAIL, OCC_ACTION_MAIL_VIEW, OCC_ACTION_UPDATE,
    OCC_ACTION_EDITOR, OCC_ACTION_AZURE, OCC_ACTION_PROFILE, OCC_ACTION_ADMIN,
    OCC_ACTION_POPUP_SETTING, OCC_ACTION_CLEAR_PASSWORDS, OCC_ACTION_SHELL, OCC_ACTION_DOCS = 100
};

typedef struct {
    COLORREF workspace, surface, panel, border, text, muted, focus, disabled;
    COLORREF accent[OCC_VIEW_COUNT], ink[OCC_VIEW_COUNT];
} occ_palette;

typedef struct {
    occ_rect bounds;
    u32 action;
    size_t item;
} occ_region;

typedef struct {
    HDC dc;
    i32 width, height;
    i32 body_size;
    i32 control_height;
    bool dark, fixture, online;
    occ_palette colors;
    occ_region* hits;
    size_t hit_count, hit_capacity;
} occ_canvas;

typedef struct {
    size_t section;
    const occupation_task_snapshot* board;
    i32 offset;
    const wchar_t* feedback;
    size_t drag_index;
    size_t drop_lane;
    occ_rect ghost;
} occ_task_view;

void occ_panel(occ_canvas* canvas, occ_rect area, COLORREF fill, COLORREF stroke, i32 radius);
void occ_text(occ_canvas* canvas, occ_rect area, const wchar_t* value, COLORREF ink,
              i32 size, i32 weight, UINT alignment);
void occ_button(occ_canvas* canvas, occ_rect area, const wchar_t* label,
                u32 action, size_t item, bool enabled, bool selected);
void occ_tab(occ_canvas* canvas, occ_rect area, const wchar_t* label,
             bool selected, COLORREF ink, COLORREF accent, bool strong);
void occ_hit(occ_canvas* canvas, occ_rect area, u32 action, size_t item);
void occ_wide(wchar_t* buffer, i32 capacity, const char* value);
occ_palette occ_colors(bool dark);
void occ_draw_tasks(occ_canvas* canvas, const occ_task_view* view);
void occ_draw_settings(occ_canvas* canvas, const occupation_profile* profile, size_t control, size_t font,
    i32 popup, bool browser_open, const wchar_t* browser_notice);
void occ_draw_engage(occ_canvas* canvas, size_t channel);
