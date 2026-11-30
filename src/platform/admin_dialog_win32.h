/*
 ** admin_dialog_win32.h - 5 functions.
 ** occ_admin_construct - Create the modal window's standard controls.
 ** occ_admin_fill - Populate the role and device lists from one catalog.
 ** occ_admin_role_fields - Display the selected role and editable permissions.
 ** occ_admin_device_fields - Display username and assignments for one device.
 ** occ_admin_start - Begin one administrative operation on a worker.
 ** See also: admin_controls_win32.c, admin_job_win32.c, admin_dialog_win32.c.
 */
#pragma once

#include "occupation_admin_win32.h"
#include "occupation_data.h"
#include "sys/builtin/types_intrinsic.h"

#define OCC_ADMIN_COMPLETE (WM_APP + 167)

typedef enum {
    OCC_ADMIN_ROLE = 200, OCC_ADMIN_ROLE_NAME, OCC_ADMIN_EDITOR, OCC_ADMIN_DEVOPS, OCC_ADMIN_CLOUD,
    OCC_ADMIN_ROLE_SAVE, OCC_ADMIN_DEVICE, OCC_ADMIN_USERNAME, OCC_ADMIN_RENAME, OCC_ADMIN_APPROVE,
    OCC_ADMIN_ASSIGNMENTS, OCC_ADMIN_ASSIGN, OCC_ADMIN_REFRESH, OCC_ADMIN_STATUS
} occ_admin_control;

typedef struct {
    HWND window;
    HANDLE worker;
    occupation_data* data;
    occ_admin_control action;
    char selected_role[65];
    char selected_device[65];
    char id[65];
    char name[257];
    const char** assignments;
    size_t assignment_count;
    bool editor;
    bool devops;
    bool cloud;
    bool completed;
    bool closing;
} occ_admin_dialog;

bool occ_admin_construct(HWND dialog);
void occ_admin_fill(occ_admin_dialog* state);
void occ_admin_role_fields(occ_admin_dialog* state);
void occ_admin_device_fields(occ_admin_dialog* state);
void occ_admin_start(occ_admin_dialog* state, occ_admin_control action);
