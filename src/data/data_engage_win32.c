/*
 ** data_engage_win32.c - 5 functions.
 ** data_engage_row - Validate one complete organization channel.
 ** data_engage_parse - Build an owned channel snapshot.
 ** data_engage_destroy - Release an owned channel snapshot.
 ** occupation_data_refresh_engage - Refetch live policy or fail closed.
 ** occupation_data_engage - Borrow the currently approved channel policy.
 ** See also: data_engage_policy_win32.c, data_sync_win32.c.
 */
#include "data_win32.h"
#include "data_model.h"

#include <stdlib.h>

static bool data_engage_row(const data_json* doc, size_t object, occupation_engage_channel* channel) {
    channel->id = data_model_text(doc, object, "id");
    channel->label = data_model_text(doc, object, "label");
    channel->url = data_model_text(doc, object, "url");
    size_t domains = data_json_field(doc, object, "domains");
    if (!channel->id || !*channel->id || !channel->label || !*channel->label || !channel->url ||
        !data_json_bool(doc, data_json_field(doc, object, "enabled"), &channel->enabled) ||
        !data_json_array_count(doc, domains, &channel->domain_count) ||
        channel->domain_count == 0 || channel->domain_count > 12) {
        return false;
    }

    const char** hosts = calloc(channel->domain_count, sizeof(*hosts));
    channel->domains = hosts;
    if (!hosts) {
        return false;
    }

    for (size_t item = domains + 1, i = 0; i < channel->domain_count; i++, item = doc->tokens[item].after) {
        hosts[i] = data_json_string(doc, item);
        if (!data_engage_domain(hosts[i])) {
            return false;
        }
    }

    occupation_engage_channel policy = *channel;
    policy.enabled = true;

    return occupation_engage_allows(&policy, channel->url);
}

static occupation_engage_snapshot* data_engage_parse(const char* json) {
    data_json doc;
    if (!data_json_parse(&doc, json)) {
        return NULL;
    }

    size_t array = data_json_field(&doc, 0, "channels");
    size_t count = 0;
    occupation_engage_snapshot* snapshot = NULL;
    if (data_json_array_count(&doc, array, &count) && count <= 16) {
        snapshot = calloc(1, sizeof(*snapshot));
    }
    if (snapshot) {
        occupation_engage_channel* rows = calloc(count, sizeof(*rows));
        snapshot->channels = rows;
        snapshot->channel_count = count;
        bool valid = rows || count == 0;
        for (size_t item = array + 1, i = 0; valid && i < count; i++, item = doc.tokens[item].after) {
            valid = data_engage_row(&doc, item, &rows[i]);
        }
        if (!valid) {
            data_engage_destroy(snapshot);
            snapshot = NULL;
        }
    }

    data_json_free(&doc);

    return snapshot;
}

void data_engage_destroy(occupation_engage_snapshot* snapshot) {
    if (!snapshot) {
        return;
    }

    if (snapshot->channels) {
        for (size_t i = 0; i < snapshot->channel_count; i++) {
            const occupation_engage_channel* row = &snapshot->channels[i];
            if (row->domains) {
                for (size_t domain = 0; domain < row->domain_count; domain++) {
                    free((void*)row->domains[domain]);
                }
            }

            free((void*)row->domains);
            free((void*)row->id);
            free((void*)row->label);
            free((void*)row->url);
        }
    }

    free((void*)snapshot->channels);
    free(snapshot);
}

bool occupation_data_refresh_engage(occupation_data* data) {
    if (!data) {
        return false;
    }

    data_response response = data->profile.approved
        ? data_command_send(data, L"GET", L"engage", NULL) : (data_response){0};
    occupation_engage_snapshot* snapshot = response.status == 200 ? data_engage_parse(response.body) : NULL;
    free(response.body);
    data_engage_destroy(data->engage);
    data->engage = snapshot;

    return snapshot != NULL;
}

const occupation_engage_snapshot* occupation_data_engage(const occupation_data* data) {
    return data && data->authenticated && data->online && data->profile.approved ? data->engage : NULL;
}
