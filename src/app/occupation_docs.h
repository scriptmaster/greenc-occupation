/*
 ** occupation_docs.h - 12 functions.
 ** occ_docs_create - Open an owned Docs workspace and its editor.
 ** occ_docs_draw - Paint the active document page and navigation.
 ** occ_docs_click - Route a press in the document workspace.
 ** occ_docs_wheel - Scroll the journal date or document list.
 ** occ_docs_visibility - Show the current editor when Docs is visible.
 ** occ_docs_command - Observe native editor changes.
 ** occ_docs_control_color - Supply matching native edit colors.
 ** occ_docs_notify - Apply a date selected in the calendar.
 ** occ_docs_save_pending - Persist changed notes before leaving.
 ** occ_docs_fixture_page - Select the synthetic fixture page.
 ** occ_docs_record_attendance - Save recent input timing in the local ledger.
 ** occ_docs_destroy - Release the workspace and controls.
 ** See also: workspace_win32.h, docs_editor_win32.c, docs_view_win32.c.
 */
#pragma once

#include "workspace_win32.h"
#include <commctrl.h>

typedef struct occ_docs occ_docs;

occ_docs* occ_docs_create(HWND owner, const wchar_t* data_root, bool fixture);
void occ_docs_draw(occ_docs* docs, occ_canvas* canvas);
bool occ_docs_click(occ_docs* docs, i32 x, i32 y);
bool occ_docs_wheel(occ_docs* docs, i32 x, i32 y, i32 delta);
void occ_docs_visibility(occ_docs* docs, bool visible);
bool occ_docs_command(occ_docs* docs, HWND control, u32 notification);
LRESULT occ_docs_control_color(occ_docs* docs, HDC dc, HWND control);
bool occ_docs_notify(occ_docs* docs, const NMHDR* notification);
bool occ_docs_save_pending(occ_docs* docs);
void occ_docs_fixture_page(occ_docs* docs, bool timesheet);
void occ_docs_record_attendance(occ_docs* docs);
void occ_docs_destroy(occ_docs* docs);
