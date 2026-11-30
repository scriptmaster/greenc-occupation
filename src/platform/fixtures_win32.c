/*
 ** fixtures_win32.c - 2 functions.
 ** occ_fixture_board - Supply deterministic synthetic sprint data.
 ** occ_fixture_profile - Supply the synthetic Settings identity.
 ** See also: desktop_win32.h, tasks_view_win32.c.
 */
#include "desktop_win32.h"

const occupation_task_snapshot* occ_fixture_board(void) {
    static const occupation_task items[] = {
        {"1", "Plan the release", "Sample sprint work", "todo", "2026-11-23"},
        {"2", "Build the installer", "Sample sprint work", "in_progress", "2026-11-23"},
        {"3", "Review the board", "Sample sprint work", "in_review", "2026-11-23"},
        {"4", "Publish the guide", "Sample sprint work", "closed", "2026-11-23"},
        {"5", "Revisit the checklist", "Sample sprint work", "deferred", "2026-11-23"},
        {"6", "Plan the next sprint", "Sample sprint work", "todo", NULL}
    };
    static const occupation_sprint_report reports[] = {
        {"2026-11-23", "2026-11-23", "2026-12-07", 1, 1, 3}
    };
    static const occupation_task_snapshot board = {
        "2026-11-23", "2026-11-23", "2026-12-07", items, sizeof(items) / sizeof(items[0]), reports, 1
    };
    return &board;
}

const occupation_profile* occ_fixture_profile(void) {
    static const occupation_profile profile = {
        "desktop-smoke", "swiftly-panda-007", "Workspace fixture", "workspace@example.test",
        true, false, false, false, false
    };
    return &profile;
}
