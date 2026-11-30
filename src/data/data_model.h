/*
 ** data_model.h - 7 functions.
 ** data_model_profile_read - Parse a workspace profile without partial updates.
 ** data_model_profile_token - Read a profile embedded in a JSON response.
 ** data_model_tasks_read - Create a board from a complete task response.
 ** data_model_tasks_destroy - Release a board and its owned strings.
 ** data_model_text - Decode one string field.
 ** data_model_admin_read - Create a complete role and device catalog.
 ** data_model_admin_destroy - Release an owned role and device catalog.
 ** See also: data_model.c, data_tasks.c, occupation_data.h.
 */
#pragma once

#include "data_json.h"
#include "occupation_data.h"

bool data_model_profile_read(const char* input, occupation_profile* profile);
bool data_model_profile_token(const data_json* doc, size_t object, occupation_profile* profile);
occupation_task_snapshot* data_model_tasks_read(const char* input);
void data_model_tasks_destroy(occupation_task_snapshot* snapshot);
char* data_model_text(const data_json* doc, size_t object, const char* field);
occupation_admin_snapshot* data_model_admin_read(const char* role_json, const char* device_json);
void data_model_admin_destroy(occupation_admin_snapshot* catalog);
