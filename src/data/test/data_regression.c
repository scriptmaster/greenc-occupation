/*
 ** data_regression.c - 6 functions.
 ** test_json - Exercise malformed input handling and Unicode round-tripping.
 ** test_workspace - Verify the real network or cached workspace path.
 ** test_writes - Exercise create, edit and own profile updates.
 ** test_roles - Verify role creation, mutation and assignment.
 ** test_engage - Check live policy and reject non-matching destinations.
 ** main - Run the requested data regression phase.
 ** See also: ../data_model.h, workspace_fixture.py.
 */
#include "../data_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool test_json(void) {
    data_json document;
    if (data_json_parse(&document, "{\"a\":[1,]}") ||
        data_json_parse(&document, "{\"a\":\"\\u00k0\"}") ||
        data_json_parse(&document, "{\"a\":01}") ||
        !data_json_parse(&document, "{\"\\u0061\":{\"n\":42,\"s\":\"\\ud83d\\ude80\",\"z\":\"\\u0000\"}}")) {
        return false;
    }

    size_t a = data_json_field(&document, 0, "a");
    size_t number = 0;
    char* decoded = data_json_string(&document, data_json_field(&document, a, "s"));
    char* nul = data_json_string(&document, data_json_field(&document, a, "z"));
    char* quoted = data_json_quote("a\n\"b");
    bool valid = data_json_size(&document, data_json_field(&document, a, "n"), &number) && number == 42 &&
        decoded && strcmp(decoded, "\xf0\x9f\x9a\x80") == 0 && !nul &&
        quoted && strcmp(quoted, "\"a\\u000a\\\"b\"") == 0;
    free(decoded);
    free(nul);
    free(quoted);
    data_json_free(&document);

    return valid;
}

static bool test_writes(occupation_data* data) {
    if (!occupation_data_set_task_status(data, "task-1", "in_review") ||
        !occupation_data_create_task(data, "Native \"backlog\"", "Next\nstep", true) ||
        !occupation_data_edit_task(data, "task-1", "Edited board task", "Updated", "in_review", false) ||
        !occupation_data_save_profile(data, "Edited fixture name", "fixture@example.test")) {
        return false;
    }

    const occupation_profile* profile = occupation_data_profile(data);
    const occupation_task_snapshot* board = occupation_data_tasks(data);

    return profile && strcmp(profile->display_name, "Edited fixture name") == 0 &&
        strcmp(profile->email, "fixture@example.test") == 0 && board && board->item_count == 3 &&
        strcmp(board->items[0].title, "Edited board task") == 0 &&
        strcmp(board->items[0].status, "in_review") == 0 &&
        strcmp(board->items[2].title, "Native \"backlog\"") == 0 && !board->items[2].sprint_id;
}

static bool test_roles(occupation_data* data) {
    if (!occupation_data_refresh_admin(data) ||
        !occupation_data_save_role(data, NULL, "Native operators", true, true, false) ||
        !occupation_data_save_role(data, "native-role", "Updated operators", false, true, true) ||
        occupation_data_save_role(data, "developer", "Blocked", false, false, false)) {
        return false;
    }

    const char* roles[] = { "native-role" };
    if (!occupation_data_approve_device(data, "pending-fixture") ||
        !occupation_data_set_device_roles(data, "pending-fixture", roles, 1) ||
        !occupation_data_rename_device(data, "pending-fixture", "renamed-otter-513")) {
        return false;
    }

    const occupation_admin_snapshot* admin = occupation_data_admin(data);
    if (!admin || admin->role_count != 2 || admin->device_count != 2) {
        return false;
    }

    const occupation_role* role = &admin->roles[1];
    const occupation_device* device = &admin->devices[1];
    return strcmp(role->name, "Updated operators") == 0 && role->cloud && role->devops && !role->editor &&
        device->profile.approved && strcmp(device->profile.username, "renamed-otter-513") == 0 &&
        device->role_count == 1 && strcmp(device->role_ids[0], "native-role") == 0;
}

static bool test_engage(occupation_data* data) {
    const occupation_engage_snapshot* policy = occupation_data_engage(data);
    if (!policy || policy->channel_count != 2 || !policy->channels[0].enabled || policy->channels[1].enabled) {
        return false;
    }

    const occupation_engage_channel* channel = &policy->channels[0];
    return occupation_engage_allows(channel, "https://web.whatsapp.com/") &&
        occupation_engage_allows(channel, "https://WEB.whatsapp.com:443/download/?item=1") &&
        !occupation_engage_allows(channel, "https://otherwhatsapp.com/") &&
        !occupation_engage_allows(channel, "https://whatsapp.com.example.com/") &&
        !occupation_engage_allows(channel, "http://web.whatsapp.com/") &&
        !occupation_engage_allows(channel, "https://web.whatsapp.com:444/") &&
        !occupation_engage_allows(channel, "https://web.whatsapp.com@example.com/") &&
        !occupation_engage_allows(channel, "https://@web.whatsapp.com/") &&
        !occupation_engage_allows(&policy->channels[1], policy->channels[1].url);
}

static bool test_workspace(bool expected_online) {
    occupation_data* data = occupation_data_create();
    if (!data) {
        return false;
    }

    bool ready = occupation_data_refresh(data, false);
    const occupation_profile* profile = occupation_data_profile(data);
    const occupation_task_snapshot* board = occupation_data_tasks(data);
    char token[OCCUPATION_ACCESS_TOKEN_CAPACITY];
    bool authenticated = occupation_data_copy_call_token(data, token);
    bool valid = ready == expected_online && occupation_data_online(data) == expected_online &&
        authenticated == expected_online && (*token != 0) == expected_online &&
        profile && profile->approved && profile->editor && !profile->devops && profile->cloud &&
        board && board->item_count == (expected_online ? 2u : 3u) && board->report_count == 1 &&
        !board->items[1].sprint_id && strcmp(board->sprint_start, "2026-11-23") == 0 &&
        strcmp(board->items[0].status, expected_online ? "todo" : "in_review") == 0;
    if (valid && expected_online) {
        valid = test_engage(data) && test_writes(data) && test_roles(data);
    }
    if (valid && !expected_online) {
        valid = !occupation_data_set_task_status(data, "task-1", "closed") &&
            !occupation_data_refresh_admin(data) && !occupation_data_admin(data) &&
            !occupation_data_refresh_engage(data) && !occupation_data_engage(data) &&
            strcmp(profile->display_name, "Edited fixture name") == 0;
    }

    occupation_data_destroy(data);

    return valid;
}

int main(int argc, char** argv) {
    if (argc != 2 || !test_json() || !test_workspace(strcmp(argv[1], "online") == 0)) {
        fputs("Native Occupation data checks failed.\n", stderr);

        return EXIT_FAILURE;
    }

    puts("Native Occupation data checks passed.");

    return EXIT_SUCCESS;
}
