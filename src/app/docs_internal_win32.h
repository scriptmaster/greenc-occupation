/*
 ** docs_internal_win32.h - 20 functions.
 ** occ_docs_page_name - Construct a compatible page filename.
 ** occ_docs_read_text - Open a bounded UTF-8 note or preview.
 ** occ_docs_write_text - Replace an edited note atomically.
 ** occ_docs_days - Populate the dated journal index.
 ** occ_docs_date_index - Locate or insert a journal date.
 ** occ_docs_open_page - Switch pages without losing unsaved text.
 ** occ_docs_document_list - Discover bounded text previews.
 ** occ_docs_document_open - Load a selected document read-only.
 ** occ_docs_edit_layout - Size and theme the child text editor.
 ** occ_docs_draw_timesheet - Show saved attendance and hourly snapshots.
 ** occ_docs_timesheet_load - Read the selected encrypted attendance record.
 ** occ_docs_read_secret - Decrypt a bounded DPAPI record for the current user.
 ** occ_docs_read_frames - Read sorted metadata for the selected day's saved images.
 ** occ_docs_snapshot_select - Load a selected stored attachment.
 ** occ_docs_snapshot_draw - Paint the historical frame list and selected preview.
 ** occ_docs_snapshot_preview - Fit the native decoded preview into the viewport.
 ** occ_docs_snapshot_subpixel - Paint an unscaled preview at its fractional vertical origin.
 ** occ_docs_replace_file - Atomically replace a local note or encrypted file.
 ** occ_docs_parse_stamp - Read an ISO time together with its UTC FILETIME ticks.
 ** occ_docs_commit_activity - Persist an observed input timestamp.
 ** See also: occupation_docs.h, docs_storage_win32.c, docs_view_win32.c, docs_input_win32.c.
 */
#pragma once

#include "occupation_docs.h"
#include "data_json.h"

#define OCC_DOCS_PATH 1024
#define OCC_DOCS_FILES 128
#define OCC_DOCS_TEXT 1048576
#define OCC_DOCS_SNAPSHOTS 96

typedef enum {
    OCC_DOC_JOURNAL, OCC_DOC_DOCUMENTS, OCC_DOC_TIMESHEET, OCC_DOC_DASHBOARD,
    OCC_DOC_EVENTS, OCC_DOC_CONTACTS, OCC_DOC_EMPLOYEES, OCC_DOC_HOLIDAYS,
    OCC_DOC_TIMESHEETS, OCC_DOC_REQUESTS, OCC_DOC_APPROVALS, OCC_DOC_COUNT
} occ_doc_page;

typedef struct {
    u64 utc_ticks;
    wchar_t hour[32], label[32], description[512];
} occ_doc_frame;

struct occ_docs {
    HWND owner, editor, calendar;
    HFONT font;
    HBRUSH edit_brush;
    HBITMAP snapshot;
    const u8* snapshot_pixels; /* Borrowed from snapshot's top-down DIB. */
    i32 snapshot_width, snapshot_height;
    COLORREF edit_background, edit_text;
    i32 font_size;
    occ_doc_page page;
    SYSTEMTIME journal_day, page_day;
    SYSTEMTIME* days;
    size_t day_count, day_scroll, file_count, file_scroll, selected_file;
    wchar_t data_root[OCC_DOCS_PATH], folder[OCC_DOCS_PATH], page_path[OCC_DOCS_PATH];
    wchar_t snapshot_folder[OCC_DOCS_PATH];
    wchar_t documents_folder[OCC_DOCS_PATH], documents[OCC_DOCS_FILES][MAX_PATH];
    wchar_t status[128], first[64], resume[64], last[64], snapshot_description[512];
    occ_rect section[2], row[OCC_DOC_COUNT], day_area, jump, page_date;
    occ_rect files, notes_toggle, save, disclosure, edit_area, snapshot_list;
    occ_rect snapshot_rows[OCC_DOCS_SNAPSHOTS];
    occ_doc_frame frames[OCC_DOCS_SNAPSHOTS];
    size_t frame_count, frame_scroll, frame_selected;
    u64 attendance_start;
    DWORD attendance_input;
    bool fixture, visible, personal, company, journal, notes, calendar_journal;
    bool loading, dirty, empty, did_save, read_only;
    bool has_timesheet, has_snapshot;
    bool attendance_recorded;
};

extern const wchar_t* const occ_doc_labels[OCC_DOC_COUNT];

bool occ_docs_page_name(occ_docs* docs);
bool occ_docs_read_text(const wchar_t* path, wchar_t** text);
bool occ_docs_write_text(occ_docs* docs);
bool occ_docs_days(occ_docs* docs);
size_t occ_docs_date_index(occ_docs* docs, SYSTEMTIME date);
bool occ_docs_open_page(occ_docs* docs, occ_doc_page page);
void occ_docs_document_list(occ_docs* docs);
bool occ_docs_document_open(occ_docs* docs, size_t index);
void occ_docs_edit_layout(occ_docs* docs, occ_canvas* c, occ_rect area);
void occ_docs_draw_timesheet(occ_docs* docs, occ_canvas* c);
void occ_docs_timesheet_load(occ_docs* docs);
char* occ_docs_read_secret(const wchar_t* path, DWORD limit, size_t* size);
void occ_docs_read_frames(occ_docs* docs, const data_json* data, size_t array);
void occ_docs_snapshot_select(occ_docs* docs, size_t index);
void occ_docs_snapshot_draw(occ_docs* docs, occ_canvas* c, occ_rect list, i32 right, i32 heading_y);
void occ_docs_snapshot_preview(occ_docs* docs, occ_canvas* c, occ_rect area);
bool occ_docs_snapshot_subpixel(occ_docs* docs, occ_canvas* c, occ_rect area);
bool occ_docs_replace_file(const wchar_t* folder, const wchar_t* path, const void* bytes, DWORD size);
bool occ_docs_parse_stamp(const char* text, SYSTEMTIME* wall, i32* offset, u64* utc_ticks);
bool occ_docs_commit_activity(occ_docs* docs, u64 utc_ticks);
