/*
 ** desktop_win32.h - 24 functions.
 ** occ_scene - Paint the workspace and collect pointer regions.
 ** occ_surface - Render the current view to a device-independent bitmap.
 ** occ_capture_bmp - Save workspace pixels without resampling.
 ** occ_fixture_board - Borrow the synthetic sprint fixture.
 ** occ_fixture_profile - Borrow the synthetic workspace profile.
 ** occ_activate - Invoke an application action from a pointer region.
 ** occ_pointer - Handle the full mouse press, drag and release sequence.
 ** occ_browser_tabs - Paint the browser chrome.
 ** occ_browser_open - Create and select a browser tab.
 ** occ_browser_action - Dispatch one browser command.
 ** occ_browser_visibility - Resize and show the selected web view.
 ** occ_browser_shutdown - Release native browser controls.
 ** occ_calls_show - Start the dedicated Calls view when first selected.
 ** occ_calls_visibility - Show only the active Calls viewport.
 ** occ_calls_update - Refresh the Calls appearance and approved session.
 ** occ_calls_shutdown - Release the dedicated Calls controller.
 ** occ_calls_session_json - Build the checked, app-local Calls session message.
 ** occ_sync - Refresh data or move a task asynchronously.
 ** occ_sync_request - Start an owned workspace mutation.
 ** occ_sync_complete - Adopt completed service data.
 ** occ_sync_shutdown - Join a pending request and release snapshots.
 ** occ_task_form - Open the native task detail or editor dialog.
 ** occ_profile_form - Open the workspace profile editor.
 ** See also: workspace_win32.h, workspace_win32.c.
 */
#pragma once
#include "workspace_win32.h"
#include "occupation_docs.h"
#include "browser_win32.h"
#include "occupation_devops.h"

#define OCC_TAB_LIMIT 16

typedef struct occ_desktop occ_desktop;
typedef struct occ_reminders occ_reminders;
typedef struct occ_mail occ_mail;
typedef struct occ_live_capture occ_live_capture;
typedef struct {
    occ_desktop* owner;
    occupation_browser* browser;
    size_t channel;
    char policy[8192];
} occ_chat_binding;
typedef enum {
    OCC_SAVE_REFRESH, OCC_SAVE_MOVE, OCC_SAVE_CREATE, OCC_SAVE_EDIT, OCC_SAVE_PROFILE
} occ_operation;

typedef struct {
    occ_operation operation;
    char task[65], status[32], title[801], details[32001];
    bool backlog;
} occ_request;
typedef struct occ_browser_tab {
    occ_desktop* owner;
    occupation_browser* browser;
    wchar_t address[2049];
    wchar_t title[192];
    struct occ_browser_tab* opener;
    bool back, forward;
    occ_view origin;
    i32 popup_width, popup_height;
} occ_browser_tab;

struct occ_desktop {
    HWND window, address;
    HFONT edit_font;
    HBRUSH address_light, address_dark;
    HANDLE editor_process;
    HWND editor_port, editor_child;
    DWORD editor_pid;
    u64 editor_deadline;
    WINDOWPLACEMENT editor_placement;
    LONG_PTR editor_style;
    wchar_t editor_feedback[128];
    occ_view view, previous;
    occ_docs* docs;
    occ_reminders* reminders;
    occ_mail* mail;
    occ_live_capture* capture;
    occ_chat_binding chats[3];
    u64 engage_deadline;
    size_t reminder_scroll;
    wchar_t reminder_notice[128], reminder_target[2049];
    bool dark, fixture, online, syncing, capture_failed, smoke, timesheet_fixture;
    size_t task_view, engage, control, font;
    i32 task_scroll;
    occ_region regions[512];
    size_t region_count;
    occ_region pressed;
    POINT down;
    bool dragging;
    size_t drop_lane;
    occ_rect ghost;
    wchar_t feedback[160], browser_notice[160];
    wchar_t path[MAX_PATH], profile[MAX_PATH], smoke_path[MAX_PATH];
    occ_browser_tab* tabs[OCC_TAB_LIMIT];
    size_t tab_count, active_tab;
    occupation_browser* calls;
    wchar_t calls_notice[160];
    occupation_data* snapshot;
    HANDLE worker;
    CRITICAL_SECTION gate;
    occupation_data* incoming;
    occupation_devops_resources devops_resources, incoming_devops_resources;
    occupation_devops_shell* devops_shell;
    bool move_succeeded;
    occ_operation operation;
};

void occ_scene(occ_desktop* state, occ_canvas* canvas);
HBITMAP occ_surface(occ_desktop* state, i32 width, i32 height, void** pixels);
bool occ_capture_bmp(occ_desktop* state, const wchar_t* path, i32 width, i32 height);
const occupation_task_snapshot* occ_fixture_board(void);
const occupation_profile* occ_fixture_profile(void);
void occ_activate(occ_desktop* state, occ_region action);
void occ_pointer(occ_desktop* state, UINT message, i32 x, i32 y);
void occ_browser_tabs(occ_desktop* state, occ_canvas* canvas);
RECT occ_browser_bounds(occ_desktop* state, const occ_browser_tab* tab);
bool occ_browser_open(occ_desktop* state, const wchar_t* address, occ_view origin);
void occ_browser_action(occ_desktop* state, occ_region action);
void occ_browser_visibility(occ_desktop* state);
void occ_browser_shutdown(occ_desktop* state);
i32 occ_browser_popup_policy(const occ_desktop* state, bool toggle);
void occ_calls_show(occ_desktop* state);
void occ_calls_visibility(occ_desktop* state);
void occ_calls_update(occ_desktop* state);
void occ_calls_shutdown(occ_desktop* state);
bool occ_calls_session_json(const occ_desktop* state, wchar_t* output, size_t capacity);
void occ_sync(occ_desktop* state, const char* task, const char* status);
void occ_sync_request(occ_desktop* state, const occ_request* request);
void occ_sync_complete(occ_desktop* state);
void occ_sync_shutdown(occ_desktop* state);
void occ_task_form(occ_desktop* state, const occupation_task* task);
void occ_profile_form(occ_desktop* state);

#define OCC_SYNC_DONE (WM_APP + 1)
#define OCC_NAVIGATE (WM_APP + 2)
