/*
 ** engage_channels_win32.c - 5 functions.
 ** occ_engage_channel - Borrow a qualifying grant from the active lease.
 ** occ_engage_url_allowed - Check each navigation against the current grant.
 ** occ_engage_update - Revoke stale controllers and lay out the selected chat.
 ** occ_engage_refresh - Start a lease when a new authenticated snapshot arrives.
 ** occ_engage_close - Release all chat controllers.
 ** See also: engage_channels_win32.h, browser_win32.h.
 */
#include <string.h>
#include <wchar.h>
#include "engage_channels_win32.h"
#include "capture_live_win32.h"

static const char* const channel_names[] = {"whatsapp", "linkedin", "instagram"};

static const occupation_engage_channel* occ_engage_channel(const occ_chat_binding* binding) {
    occ_desktop* s = binding->owner;
    if (!s || s->fixture || !s->snapshot || !s->online || GetTickCount64() >= s->engage_deadline) {
        return NULL;
    }

    const occupation_engage_snapshot* policy = occupation_data_engage(s->snapshot);
    for (size_t i = 0; policy && i < policy->channel_count; ++i) {
        const occupation_engage_channel* channel = &policy->channels[i];
        if (channel->enabled && !strcmp(channel->id, channel_names[binding->channel])) {
            return channel;
        }
    }

    return NULL;
}

static bool occ_engage_url_allowed(void* context, const wchar_t* address) {
    const occ_chat_binding* binding = context;
    const occupation_engage_channel* channel = occ_engage_channel(binding);
    char url[8193];
    return channel && WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, address, -1,
        url, sizeof(url), NULL, NULL) && occupation_engage_allows(channel, url);
}

void occ_engage_update(occ_desktop* s) {
    if (!s->window || s->fixture) { return; }
    RECT bounds;
    if (!GetClientRect(s->window, &bounds)) { return; }
    bounds.left = 46;
    bounds.top = 155;
    bounds.right -= 46;
    bounds.bottom -= 46;
    for (size_t i = 0; i < 3; ++i) {
        occ_chat_binding* view = &s->chats[i];
        view->owner = s;
        view->channel = i;
        const occupation_engage_channel* channel = occ_engage_channel(view);
        char key[sizeof(view->policy)] = {0};
        size_t used = 0;
        for (size_t domain = 0; channel && domain <= channel->domain_count; ++domain) {
            const char* word = domain ? channel->domains[domain - 1] : channel->url;
            size_t length = strlen(word);
            if (length >= sizeof(key) - used - 1) {
                channel = NULL;
                break;
            }
            memcpy(key + used, word, length);
            used += length;
            key[used++] = '\n';
        }

        bool selected = s->view == OCC_ENGAGE && s->engage == i + 1;
        if (view->browser && (!channel || strcmp(view->policy, key))) {
            occ_capture_closed(s, view->browser);
            occupation_browser_destroy(view->browser);
            view->browser = NULL;
            InvalidateRect(s->window, NULL, FALSE);
        }

        if (channel && selected && !view->browser) {
            wchar_t url[4097], profile[MAX_PATH];
            occ_wide(url, 4097, channel->url);
            wchar_t name[32];
            occ_wide(name, 32, channel_names[i]);
            if (url[0] && swprintf(profile, MAX_PATH, L"%ls\\Engage\\%ls", s->path, name) >= 0) {
                HRESULT error;
                const occupation_browser_config config = {s->window, profile, url, view, NULL, NULL};
                view->browser = occupation_browser_create_restricted(&config, occ_engage_url_allowed, &error);
                if (view->browser) { memcpy(view->policy, key, used + 1); }
            }
        }

        occupation_browser_layout(view->browser, bounds, selected);
    }
}

void occ_engage_refresh(occ_desktop* s) {
    s->engage_deadline = s->snapshot && occupation_data_engage(s->snapshot) ? GetTickCount64() + 25000 : 0;
    occ_engage_update(s);
}

void occ_engage_close(occ_desktop* s) {
    for (size_t i = 0; i < 3; ++i) {
        occ_capture_closed(s, s->chats[i].browser);
        occupation_browser_destroy(s->chats[i].browser);
        s->chats[i].browser = NULL;
    }
}
