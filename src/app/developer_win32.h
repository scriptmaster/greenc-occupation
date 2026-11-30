/*
 ** developer_win32.h - 4 functions.
 ** occ_editor_open - Start the executable packaged beside the workspace.
 ** occ_editor_tick - Attach or detect exit of the editor window.
 ** occ_editor_layout - Size and show the child viewport.
 ** occ_editor_close - Detach the editor without closing its documents.
 ** See also: editor_host_win32.c, desktop_win32.h.
 */
#pragma once
#include "desktop_win32.h"

void occ_editor_open(occ_desktop* state);
void occ_editor_tick(occ_desktop* state);
void occ_editor_layout(occ_desktop* state);
void occ_editor_close(occ_desktop* state);
