/*
 ** workspace_sync_win32.c - 5 functions.
 ** occ_sync_thread - Refresh or move a task outside the UI thread.
 ** occ_sync - Start one service operation.
 ** occ_sync_request - Own the copied request on a worker.
 ** occ_sync_complete - Adopt the finished owned snapshot and redraw.
 ** occ_sync_shutdown - Join the worker and free its cache snapshots.
 ** See also: desktop_win32.h, occupation_data.h.
 */
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "desktop_win32.h"
#include "developer_win32.h"
#include "engage_channels_win32.h"

#ifdef OCC_WITH_DATA
typedef struct {
    occ_desktop* owner;
    occ_request request;
    bool away;
} occ_sync_job;

static DWORD WINAPI occ_sync_thread(void* context) {
    occ_sync_job* job = context;
    occ_desktop* s = job->owner;
    occupation_data* data = occupation_data_create();
    occupation_devops_resources resources = {0};
    bool success = false;
    const occ_request* request = &job->request;
    if (data && (request->operation == OCC_SAVE_REFRESH || occupation_data_refresh(data, job->away))) {
        switch (request->operation) {
            case OCC_SAVE_REFRESH: success = occupation_data_refresh(data, job->away); break;
            case OCC_SAVE_MOVE: success = occupation_data_set_task_status(data, request->task, request->status); break;
            case OCC_SAVE_CREATE: success = occupation_data_create_task(data, request->title, request->details, request->backlog); break;
            case OCC_SAVE_EDIT:
                success = occupation_data_edit_task(data, request->task, request->title, request->details,
                    request->status, request->backlog);
                break;
            case OCC_SAVE_PROFILE: success = occupation_data_save_profile(data, request->title, request->details); break;
        }
        (void)occ_devops_load_resources(data, &resources);
    }

    EnterCriticalSection(&s->gate);
    s->incoming = data;
    s->incoming_devops_resources = resources;
    s->move_succeeded = success;
    LeaveCriticalSection(&s->gate);
    PostMessageW(s->window, OCC_SYNC_DONE, 0, 0);
    free(job);
    return 0;
}
#endif

void occ_sync(occ_desktop* s, const char* task, const char* status) {
    occ_request request = {.operation = task ? OCC_SAVE_MOVE : OCC_SAVE_REFRESH};
    if (task) {
        if (!status || strlen(task) >= sizeof(request.task) || strlen(status) >= sizeof(request.status)) {
            return;
        }

        strcpy(request.task, task);
        strcpy(request.status, status);
    }

    occ_sync_request(s, &request);
}

void occ_sync_request(occ_desktop* s, const occ_request* request) {
#ifdef OCC_WITH_DATA
    if (s->fixture || s->syncing || (request->operation != OCC_SAVE_REFRESH && !s->online)) {
        return;
    }

    occ_sync_job* job = calloc(1, sizeof(*job));
    if (!job) { return; }
    job->owner = s;
    job->request = *request;
    LASTINPUTINFO input = {sizeof(input), 0};
    job->away = GetLastInputInfo(&input) && (u32)(GetTickCount() - input.dwTime) >= 120000u;
    s->syncing = true;
    s->operation = request->operation;
    s->worker = CreateThread(NULL, 0, occ_sync_thread, job, 0, NULL);
    if (!s->worker) {
        free(job);
        s->syncing = false;
        return;
    }

    if (s->operation != OCC_SAVE_REFRESH) {
        wcscpy(s->feedback, s->operation == OCC_SAVE_MOVE ? L"Moving task…" : L"Saving changes…");
    }
#else
    (void)s;
    (void)request;
#endif
}

void occ_sync_complete(occ_desktop* s) {
#ifdef OCC_WITH_DATA
    if (!s->worker) { return; }
    WaitForSingleObject(s->worker, INFINITE);
    CloseHandle(s->worker);
    s->worker = NULL;

    EnterCriticalSection(&s->gate);
    occupation_data* result = s->incoming;
    s->incoming = NULL;
    s->devops_resources = s->incoming_devops_resources;
    LeaveCriticalSection(&s->gate);
    if (result) {
        occupation_data_destroy(s->snapshot);
        s->snapshot = result;
        s->online = occupation_data_online(result);
        occ_engage_refresh(s);
    }

    const occupation_profile* profile = s->snapshot ? occupation_data_profile(s->snapshot) : NULL;
    if (s->devops_shell) { occ_devops_shell_revalidate(s->devops_shell, result); }
    if ((!profile || !profile->approved || !profile->editor) && s->editor_process) {
        occ_editor_close(s);
    }

    if ((s->view == OCC_EDITOR && (!profile || !profile->approved || !profile->editor)) ||
        (s->view == OCC_CLOUD && (!profile || !profile->approved || (!profile->devops && !profile->cloud)))) {
        occ_activate(s, (occ_region){{0}, OCC_ACTION_PAGE, OCC_TASKS});
    }

    if (s->operation == OCC_SAVE_REFRESH) {
        s->feedback[0] = L'\0';
    } else if (s->operation == OCC_SAVE_MOVE) {
        wcscpy(s->feedback, s->move_succeeded ? L"Task moved." : L"Task could not be moved.");
    } else {
        wcscpy(s->feedback, s->move_succeeded ? L"Changes saved." : L"Changes could not be saved.");
    }

    s->syncing = false;
    s->pressed.action = 0;
    s->dragging = false;
    s->drop_lane = SIZE_MAX;
    if (GetCapture() == s->window) { ReleaseCapture(); }
    occ_calls_update(s);
    InvalidateRect(s->window, NULL, FALSE);
#else
    (void)s;
#endif
}

void occ_sync_shutdown(occ_desktop* s) {
#ifdef OCC_WITH_DATA
    if (s->worker) {
        WaitForSingleObject(s->worker, INFINITE);
        CloseHandle(s->worker);
        s->worker = NULL;
    }

    occupation_data_destroy(s->incoming);
    occupation_data_destroy(s->snapshot);
#else
    (void)s;
#endif
}
