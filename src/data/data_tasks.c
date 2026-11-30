/*
 ** data_tasks.c - 5 functions.
 ** data_task_read - Fill one task row and validate required properties.
 ** data_report_read - Fill one sprint report row.
 ** data_task_rows_read - Allocate and decode the task and report arrays.
 ** data_model_tasks_read - Create one owned sprint board.
 ** data_model_tasks_destroy - Release the board and partially filled rows.
 ** See also: data_model.h, data_model.c.
 */
#include "data_model.h"

#include <stdlib.h>

static bool data_task_read(const data_json* doc, size_t object, occupation_task* task) {
    size_t sprint = data_json_field(doc, object, "sprintId");
    task->id = data_model_text(doc, object, "id");
    task->title = data_model_text(doc, object, "title");
    task->description = data_model_text(doc, object, "description");
    task->status = data_model_text(doc, object, "status");
    task->sprint_id = data_json_string(doc, sprint);

    return task->id && *task->id && task->title && task->description && task->status &&
        (task->sprint_id || (sprint < doc->count && doc->tokens[sprint].kind == DATA_JSON_NULL));
}

static bool data_report_read(const data_json* doc, size_t object, occupation_sprint_report* report) {
    report->sprint_id = data_model_text(doc, object, "sprintId");
    report->start = data_model_text(doc, object, "start");
    report->end = data_model_text(doc, object, "end");

    return report->sprint_id && report->start && report->end &&
        data_json_size(doc, data_json_field(doc, object, "closed"), &report->closed) &&
        data_json_size(doc, data_json_field(doc, object, "deferred"), &report->deferred) &&
        data_json_size(doc, data_json_field(doc, object, "remaining"), &report->remaining);
}

static bool data_task_rows_read(const data_json* doc, occupation_task_snapshot* snapshot) {
    size_t tasks = data_json_field(doc, 0, "tasks");
    size_t reports = data_json_field(doc, 0, "reports");
    if (!data_json_array_count(doc, tasks, &snapshot->item_count) ||
        !data_json_array_count(doc, reports, &snapshot->report_count)) {
        return false;
    }

    occupation_task* rows = calloc(snapshot->item_count, sizeof(*rows));
    occupation_sprint_report* summaries = calloc(snapshot->report_count, sizeof(*summaries));
    snapshot->items = rows;
    snapshot->reports = summaries;
    if ((!rows && snapshot->item_count != 0) || (!summaries && snapshot->report_count != 0)) {
        return false;
    }

    for (size_t item = tasks + 1, index = 0; index < snapshot->item_count; index++, item = doc->tokens[item].after) {
        if (!data_task_read(doc, item, &rows[index])) {
            return false;
        }
    }
    for (size_t item = reports + 1, index = 0; index < snapshot->report_count; index++, item = doc->tokens[item].after) {
        if (!data_report_read(doc, item, &summaries[index])) {
            return false;
        }
    }

    return true;
}

occupation_task_snapshot* data_model_tasks_read(const char* input) {
    data_json doc;
    if (!data_json_parse(&doc, input)) {
        return NULL;
    }

    occupation_task_snapshot* snapshot = calloc(1, sizeof(*snapshot));
    if (snapshot) {
        size_t sprint = data_json_field(&doc, 0, "currentSprint");
        snapshot->sprint_id = data_model_text(&doc, sprint, "id");
        snapshot->sprint_start = data_model_text(&doc, sprint, "start");
        snapshot->sprint_end = data_model_text(&doc, sprint, "end");
        if (!snapshot->sprint_id || !*snapshot->sprint_id || !snapshot->sprint_start ||
            !snapshot->sprint_end || !data_task_rows_read(&doc, snapshot)) {
            data_model_tasks_destroy(snapshot);
            snapshot = NULL;
        }
    }

    data_json_free(&doc);

    return snapshot;
}

void data_model_tasks_destroy(occupation_task_snapshot* snapshot) {
    if (!snapshot) {
        return;
    }

    if (snapshot->items) {
        for (size_t i = 0; i < snapshot->item_count; i++) {
            const occupation_task* task = &snapshot->items[i];
            free((void*)task->id);
            free((void*)task->title);
            free((void*)task->description);
            free((void*)task->status);
            free((void*)task->sprint_id);
        }
    }
    if (snapshot->reports) {
        for (size_t i = 0; i < snapshot->report_count; i++) {
            const occupation_sprint_report* report = &snapshot->reports[i];
            free((void*)report->sprint_id);
            free((void*)report->start);
            free((void*)report->end);
        }
    }

    free((void*)snapshot->items);
    free((void*)snapshot->reports);
    free((void*)snapshot->sprint_id);
    free((void*)snapshot->sprint_start);
    free((void*)snapshot->sprint_end);
    free(snapshot);
}
