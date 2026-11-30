/*
 ** occupation_data.h - 20 functions.
 ** occupation_data_create - Load the encrypted cache and open a workspace client.
 ** occupation_data_destroy - Release an owned workspace client and its snapshots.
 ** occupation_data_refresh - Refresh server reachability, profile, presence and tasks.
 ** occupation_data_set_task_status - Commit a task status change and reload the board.
 ** occupation_data_create_task - Add a To Do task to the current sprint or backlog.
 ** occupation_data_edit_task - Save a task's text, status and sprint assignment.
 ** occupation_data_save_profile - Edit the enrolled user's display name and email.
 ** occupation_data_online - Return the last observed server reachability.
 ** occupation_data_profile - Borrow the active or cached profile.
 ** occupation_data_tasks - Borrow the current or cached sprint board.
 ** occupation_data_refresh_admin - Load approved-administrator role and device data.
 ** occupation_data_admin - Borrow the current role and device lists.
 ** occupation_data_save_role - Create or edit a custom role.
 ** occupation_data_set_device_roles - Replace a device's assigned roles.
 ** occupation_data_approve_device - Approve a waiting installation.
 ** occupation_data_rename_device - Assign a device's workspace username.
 ** occupation_data_copy_call_token - Copy a current token for the restricted Calls page.
 ** occupation_data_refresh_engage - Load the active company channel policy.
 ** occupation_data_engage - Borrow the currently authorized policy.
 ** occupation_engage_allows - Check an HTTPS navigation against one enabled channel.
 ** See also: data_session_win32.c, data_model.c.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define OCCUPATION_ACCESS_TOKEN_CAPACITY 44u

typedef struct occupation_data occupation_data;

typedef struct {
    char id[65];
    char username[49];
    char display_name[513];
    char email[255];
    bool approved;
    bool administrator;
    bool editor;
    bool devops;
    bool cloud;
} occupation_profile;

typedef struct {
    const char* id;
    const char* title;
    const char* description;
    const char* status;
    const char* sprint_id; /* Null for backlog items. */
} occupation_task;

typedef struct {
    const char* sprint_id;
    const char* start;
    const char* end;
    size_t closed;
    size_t deferred;
    size_t remaining;
} occupation_sprint_report;

typedef struct {
    const char* sprint_id;
    const char* sprint_start;
    const char* sprint_end;
    const occupation_task* items;
    size_t item_count;
    const occupation_sprint_report* reports;
    size_t report_count;
} occupation_task_snapshot;

typedef struct {
    const char* id;
    const char* name;
    bool editor;
    bool devops;
    bool cloud;
    bool built_in;
} occupation_role;

typedef struct {
    occupation_profile profile;
    const char* const* role_ids;
    size_t role_count;
} occupation_device;

typedef struct {
    const occupation_role* roles;
    size_t role_count;
    const occupation_device* devices;
    size_t device_count;
} occupation_admin_snapshot;

typedef struct {
    const char* id;
    const char* label;
    const char* url;
    const char* const* domains;
    size_t domain_count;
    bool enabled;
} occupation_engage_channel;

typedef struct {
    const occupation_engage_channel* channels;
    size_t channel_count;
} occupation_engage_snapshot;

/* This handle is confined to one thread. Snapshots are valid until the next mutation or destroy. */
occupation_data* occupation_data_create(void);
void occupation_data_destroy(occupation_data* data);
bool occupation_data_refresh(occupation_data* data, bool away);
bool occupation_data_set_task_status(occupation_data* data, const char* id, const char* status);
bool occupation_data_create_task(occupation_data* data, const char* title, const char* description, bool backlog);
bool occupation_data_edit_task(occupation_data* data, const char* id, const char* title, const char* description,
    const char* status, bool backlog);
bool occupation_data_save_profile(occupation_data* data, const char* display_name, const char* email);
bool occupation_data_online(const occupation_data* data);
const occupation_profile* occupation_data_profile(const occupation_data* data);
const occupation_task_snapshot* occupation_data_tasks(const occupation_data* data);
bool occupation_data_refresh_admin(occupation_data* data);
const occupation_admin_snapshot* occupation_data_admin(const occupation_data* data);
bool occupation_data_save_role(occupation_data* data, const char* id_or_null, const char* name,
    bool editor, bool devops, bool cloud);
bool occupation_data_set_device_roles(occupation_data* data, const char* device_id,
    const char* const* role_ids, size_t count);
bool occupation_data_approve_device(occupation_data* data, const char* id);
bool occupation_data_rename_device(occupation_data* data, const char* id, const char* username);
bool occupation_data_copy_call_token(const occupation_data* data, char token[OCCUPATION_ACCESS_TOKEN_CAPACITY]);
bool occupation_data_refresh_engage(occupation_data* data);
const occupation_engage_snapshot* occupation_data_engage(const occupation_data* data);
bool occupation_engage_allows(const occupation_engage_channel* channel, const char* https_url);
