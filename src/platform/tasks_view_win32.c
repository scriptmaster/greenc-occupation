/*
 ** tasks_view_win32.c - 5 functions.
 ** occ_sprint_range - Format the server's sprint dates for display.
 ** occ_task_card - Render a title and a short description.
 ** occ_task_lanes - Render five status columns and register visible cards.
 ** occ_task_lists - Render the backlog or sprint summaries.
 ** occ_draw_tasks - Draw the selected task view.
 ** See also: workspace_win32.h, board_layout.c, task_input_win32.c.
 */
#include <stdio.h>
#include <wchar.h>
#include "workspace_win32.h"

static const wchar_t* const lane_names[] = {L"To Do", L"In Progress", L"In Review", L"Closed", L"Deferred"};

static void occ_sprint_range(wchar_t* output, size_t count, const char* start, const char* end) {
    const char* dates[] = {start, end};
    wchar_t text[2][32] = {{0}};
    for (size_t i = 0; i < 2; ++i) {
        SYSTEMTIME day = {0};
        if (dates[i] && sscanf(dates[i], "%hu-%hu-%hu", &day.wYear, &day.wMonth, &day.wDay) == 3 &&
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &day, L"MMM d, yyyy", text[i], 32, NULL)) {
            continue;
        }

        occ_wide(text[i], 32, dates[i]);
    }

    swprintf(output, count, L"%ls – %ls", text[0], text[1]);
}

static void occ_task_card(occ_canvas* c, occ_rect area, const occupation_task* task, bool backlog, bool ghost) {
    occ_palette p = c->colors;
    if (ghost) {
        occ_panel(c, OCC_RECT(area.left + 2, area.top + 4, area.right + 2, area.bottom + 4),
            p.border, CLR_INVALID, 8);
    }

    occ_panel(c, area, p.surface, ghost ? p.focus : p.border, 8);
    wchar_t text[320];
    occ_wide(text, 320, task->title);
    occ_text(c, OCC_RECT(area.left + 11, area.top + 8, area.right - 9, area.top + 29),
        text, p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
    size_t lane = occ_sprint_status(task->status);
    occ_wide(text, 320, task->description);
    wchar_t* newline = wcspbrk(text, L"\r\n");
    if (newline) { *newline = L'\0'; }

    occ_text(c, OCC_RECT(area.left + 11, area.top + 31, area.right - 9, area.bottom - 6),
        backlog && lane < 5 ? lane_names[lane] : text, p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
}

static void occ_task_lanes(occ_canvas* c, const occ_task_view* view, i32 delta) {
    const occ_view accents[] = {OCC_SETTINGS, OCC_BROWSER, OCC_ENGAGE, OCC_TASKS, OCC_DOCS};
    const occupation_task_snapshot* board = view->board;
    for (size_t lane = 0; lane < 5; ++lane) {
        occ_rect area = occ_lane_bounds(c->width, c->height, delta, lane);
        occ_palette p = c->colors;
        occ_panel(c, area, p.panel, lane == view->drop_lane ? p.focus : p.border, 8);

        size_t count = 0;
        if (board) {
            for (size_t i = 0; i < board->item_count; ++i) {
                const occupation_task* task = &board->items[i];
                if (task->sprint_id && !strcmp(task->sprint_id, board->sprint_id) &&
                    occ_sprint_status(task->status) == lane) {
                    ++count;
                }
            }
        }

        wchar_t caption[80];
        swprintf(caption, 80, L"%ls  ·  %zu", lane_names[lane], count);
        occ_panel(c, OCC_RECT(area.left + 9, area.top + 9, area.right - 9, area.top + 46),
            p.accent[accents[lane]], p.border, 8);
        occ_text(c, OCC_RECT(area.left + 18, area.top + 9, area.right - 16, area.top + 46),
            caption, p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);

        if (!count) {
            occ_text(c, OCC_RECT(area.left + 13, area.top + 54, area.right - 10, area.top + 78),
                L"No tasks.", p.muted, c->body_size, FW_SEMIBOLD, DT_LEFT);
            continue;
        }

        i32 cursor = 0;
        for (size_t i = 0; i < board->item_count; ++i) {
            const occupation_task* task = &board->items[i];
            if (!task->sprint_id || strcmp(task->sprint_id, board->sprint_id) ||
                occ_sprint_status(task->status) != lane) {
                continue;
            }

            i32 row = cursor++ - view->offset;
            i32 top = area.top + 52 + row * 65;
            if (row < 0 || top + 59 > area.bottom - 3) {
                continue;
            }

            occ_rect card = OCC_RECT(area.left + 9, top, area.right - 9, top + 59);
            if (view->drag_index == i) {
                occ_panel(c, card, p.panel, p.focus, 8);
            } else {
                occ_task_card(c, card, task, false, false);
            }

            occ_hit(c, card, OCC_ACTION_TASK, i);
        }
    }

    if (board && view->drag_index < board->item_count) {
        occ_task_card(c, view->ghost, &board->items[view->drag_index], false, true);
    }
}

static void occ_task_lists(occ_canvas* c, const occ_task_view* view, i32 delta) {
    const occupation_task_snapshot* board = view->board;
    occ_palette p = c->colors;
    if (view->section == 1) {
        const wchar_t* hint = c->online ? L"Open a task to assign it to the current sprint."
            : L"Reconnect to assign cached tasks to the current sprint.";
        occ_text(c, OCC_RECT(50, 234 + delta, c->width - 50, 256 + delta), hint,
            p.muted, c->body_size, FW_SEMIBOLD, DT_LEFT);
        i32 cursor = 0;
        for (size_t i = 0; board && i < board->item_count; ++i) {
            if (board->items[i].sprint_id) { continue; }

            i32 row = cursor++ - view->offset;
            i32 top = 262 + delta + 65 * row;
            if (row < 0 || top + 59 > c->height - 45) { continue; }

            occ_rect bounds = OCC_RECT(46, top, c->width - 46, top + 59);
            occ_task_card(c, bounds, &board->items[i], true, false);
            occ_hit(c, bounds, OCC_ACTION_TASK, i);
        }

        return;
    }

    occ_text(c, OCC_RECT(46, 230 + delta, c->width - 46, 251 + delta), L"Sprint reports",
        p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
    for (size_t i = (size_t)view->offset; board && i < board->report_count; ++i) {
        const occupation_sprint_report* report = &board->reports[i];
        i32 top = 258 + delta + (i32)(i - (size_t)view->offset) * 63;
        if (top + 55 > c->height - 45) { break; }

        wchar_t range[100], line[180];
        occ_sprint_range(range, 100, report->start, report->end);
        swprintf(line, 180, L"%ls%ls", range, report->sprint_id && !strcmp(report->sprint_id, board->sprint_id)
            ? L"  ·  Current sprint" : L"");
        occ_panel(c, OCC_RECT(46, top, c->width - 46, top + 55), p.panel, p.border, 8);
        occ_text(c, OCC_RECT(55, top + 9, c->width - 55, top + 29), line,
            p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
        swprintf(line, 180, L"%zu closed  ·  %zu deferred  ·  %zu remaining",
            report->closed, report->deferred, report->remaining);
        occ_text(c, OCC_RECT(55, top + 29, c->width - 55, top + 48), line,
            p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
    }
}

void occ_draw_tasks(occ_canvas* c, const occ_task_view* view) {
    i32 step = c->control_height - 32;
    i32 delta = step * 2;
    occ_palette p = c->colors;
    const occupation_task_snapshot* board = view->board;
    wchar_t title[160] = L"Sprint tasks";
    if (board && board->sprint_id) {
        wchar_t range[100];
        occ_sprint_range(range, 100, board->sprint_start, board->sprint_end);
        swprintf(title, 160, L"Current sprint · %ls", range);
    }

    occ_text(c, OCC_RECT(33, 66 + step, c->width - 33, 103 + step), title,
        p.ink[OCC_TASKS], c->body_size + 12, FW_SEMIBOLD, DT_LEFT);
    occ_button(c, OCC_RECT(33, 112 + step, 120, 112 + delta + 32), L"New task",
        OCC_ACTION_NEW_TASK, 0, c->online, false);
    occ_button(c, OCC_RECT(127, 112 + step, 204, 112 + delta + 32), L"Refresh",
        OCC_ACTION_REFRESH, 0, true, false);
    const wchar_t* feedback = view->feedback ? view->feedback : c->online ? L"Tasks are up to date."
        : board ? L"Offline. Showing the last synced tasks." : L"Waiting for workspace tasks.";
    occ_text(c, OCC_RECT(33, 157 + delta, c->width - 33, 180 + delta),
        feedback, p.muted, c->body_size, FW_NORMAL, DT_LEFT);
    occ_panel(c, OCC_RECT(33, 218 + delta, c->width - 33, c->height - 33), p.surface, p.border, 12);
    occ_panel(c, OCC_RECT(33, 218 + delta, 48, 230 + delta), p.surface, CLR_INVALID, 0);
    occ_panel(c, OCC_RECT(33, 218 + delta, 34, 230 + delta), p.border, CLR_INVALID, 0);

    const wchar_t* sections[] = {L"Board", L"Backlog", L"Reports"};
    for (size_t item = 0; item < 3; ++item) {
        i32 left = 33 + (i32)item * 100;
        occ_rect tab = OCC_RECT(left, 185 + delta, left + 96, 219 + delta);
        occ_tab(c, tab, sections[item], item == view->section, p.text, p.panel, item == view->section);
        occ_hit(c, tab, OCC_ACTION_TASK_VIEW, item);
    }

    if (view->section == 0) {
        occ_task_lanes(c, view, delta);
    } else {
        occ_task_lists(c, view, delta);
    }
}
