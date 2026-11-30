/*
 ** board_layout.c - 4 functions.
 ** occ_lane_bounds - Divide the board into five task columns.
 ** occ_contains - Check exclusive client-pixel bounds.
 ** occ_sprint_status - Identify a task column by its server status.
 ** occ_status_code - Supply the server status associated with a column.
 ** See also: occupation.h, tasks_view_win32.c.
 */
#include <string.h>
#include "occupation.h"

static const char* const codes[] = {"todo", "in_progress", "in_review", "closed", "deferred"};

occ_rect occ_lane_bounds(i32 width, i32 height, i32 header_delta, size_t lane) {
    i32 extent = width - 92;
    i32 position = (i32)lane;
    occ_rect area = {46 + (extent * position + 2) / 5, 231 + header_delta,
                    40 + (extent * (position + 1) + 2) / 5, height - 46};
    return area;
}

bool occ_contains(occ_rect area, i32 x, i32 y) {
    return x >= area.left && x < area.right && y >= area.top && y < area.bottom;
}

size_t occ_sprint_status(const char* value) {
    for (size_t lane = 0; lane < 5; ++lane) {
        if (value && !strcmp(codes[lane], value)) {
            return lane;
        }
    }

    return 5;
}

const char* occ_status_code(size_t lane) {
    return lane < 5 ? codes[lane] : NULL;
}
