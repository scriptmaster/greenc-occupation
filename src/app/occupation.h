/*
 ** occupation.h - 5 functions.
 ** occ_workspace_run - Own the native workspace process.
 ** occ_lane_bounds - Locate a task column in the workspace.
 ** occ_contains - Test a point against an exclusive rectangle.
 ** occ_sprint_status - Map a server task status to its column index.
 ** occ_status_code - Return the server status for a column.
 ** See also: main.c, board_layout.c, workspace_win32.c.
 */
#pragma once
#include <stdbool.h>
#include "sys/builtin/types_intrinsic.h"

typedef struct {
    i32 left, top, right, bottom;
} occ_rect;

typedef enum {
    OCC_TASKS, OCC_BROWSER, OCC_ENGAGE, OCC_DOCS, OCC_CALLS, OCC_SETTINGS,
    OCC_EDITOR, OCC_CLOUD, OCC_VIEW_COUNT
} occ_view;

int occ_workspace_run(int argc, char** argv);
occ_rect occ_lane_bounds(i32 width, i32 height, i32 header_delta, size_t lane);
bool occ_contains(occ_rect area, i32 x, i32 y);
size_t occ_sprint_status(const char* value);
const char* occ_status_code(size_t lane);
