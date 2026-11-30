/*
 ** workspace_scene_win32.c - 4 functions.
 ** occ_current_profile - Return only the active image's profile.
 ** occ_workspace_tab - Paint a compact workspace tab and register its visible hit area.
 ** occ_topbar - Draw workspace tabs, actions, and the server indicator.
 ** occ_scene - Paint the same scene for the desktop and screenshot fixture.
 ** See also: desktop_win32.h, canvas_win32.c.
 */
#include "desktop_win32.h"
#include "reminders_win32.h"
#include "occupation_mail.h"

static const occupation_profile* occ_current_profile(occ_desktop* state) {
    if (state->fixture) { return occ_fixture_profile(); }
#ifdef OCC_WITH_DATA
    if (state->snapshot) { return occupation_data_profile(state->snapshot); }
#endif
    return NULL;
}

static void occ_workspace_tab(occ_desktop* state, occ_canvas* canvas, occ_rect area,
                              const wchar_t* label, occ_view view) {
    bool selected = state->view == view;
    occ_palette palette = canvas->colors;
    COLORREF fill = selected ? OCC_RGB(248, 231, 181) : palette.surface;
    COLORREF border = selected ? OCC_RGB(160, 124, 52) : palette.border;
    COLORREF ink = selected ? OCC_RGB(73, 52, 20) : palette.text;
    if (state->dark) {
        fill = selected ? OCC_RGB(83, 69, 33) : OCC_RGB(40, 47, 43);
        border = selected ? OCC_RGB(185, 155, 81) : OCC_RGB(64, 76, 68);
        ink = selected ? OCC_RGB(255, 241, 196) : OCC_RGB(231, 239, 234);
    }

    occ_panel(canvas, area, fill, border, 3);
    occ_text(canvas, area, label, ink, canvas->body_size, FW_NORMAL, DT_CENTER);
    occ_hit(canvas, area, OCC_ACTION_PAGE, view);
}

static void occ_topbar(occ_desktop* s, occ_canvas* c, i32 bar) {
    const wchar_t* names[] = {L"☷ Tasks", L"◎ Browser", L"✉ Engage", L"♧ Docs"};
    const i32 left[] = {16, 98, 193, 285};
    const i32 right[] = {94, 189, 281, 363};
    for (size_t i = 0; i < 4; ++i) {
        occ_rect area = OCC_RECT(left[i], 10, right[i], bar + 1);
        occ_workspace_tab(s, c, area, names[i], (occ_view)i);
    }

    const occupation_profile* profile = occ_current_profile(s);
    i32 service_x = 368;
    if (profile && profile->approved && profile->editor && s->view != OCC_BROWSER) {
        occ_rect area = OCC_RECT(service_x, 10, service_x + 79, bar + 1);
        occ_workspace_tab(s, c, area, L"Dev", OCC_EDITOR);
        service_x += 83;
    }

    if (profile && profile->approved && (profile->devops || profile->cloud) && s->view != OCC_BROWSER) {
        occ_rect area = OCC_RECT(service_x, 10, service_x + 111, bar + 1);
        const wchar_t* label = profile->devops && profile->cloud ? L"DevOps / Cloud" :
            profile->cloud ? L"Cloud" : L"DevOps";
        occ_workspace_tab(s, c, area, label, OCC_CLOUD);
    }

    i32 x = c->width;
    i32 height = c->control_height;
    occ_button(c, OCC_RECT(x - 288, 11, x - 254, 11 + height), L"‹", OCC_ACTION_BACK, 0, true, false);
    occ_workspace_tab(s, c, OCC_RECT(x - 246, 11, x - 174, 11 + height), L"Calls", OCC_CALLS);
    occ_button(c, OCC_RECT(x - 166, 13, x - 128, 13 + height), L"▣", OCC_ACTION_CAPTURE, 0, true, false);
    occ_button(c, OCC_RECT(x - 122, 13, x - 88, 13 + height), s->dark ? L"☀" : L"☾",
        OCC_ACTION_THEME, 0, true, false);
    occ_panel(c, OCC_RECT(x - 76, 23, x - 67, 32), c->online ? RGB(42, 138, 91) : RGB(182, 66, 68), CLR_INVALID, 5);
    occ_button(c, OCC_RECT(x - 54, 13, x - 16, 13 + height), L"⚙", OCC_ACTION_PAGE, OCC_SETTINGS, true, false);
}

void occ_scene(occ_desktop* s, occ_canvas* c) {
    occ_palette p = c->colors;
    i32 bar = c->control_height + 17;
    occ_panel(c, OCC_RECT(0, 0, c->width, c->height), p.workspace, CLR_INVALID, 0);
    if (s->view == OCC_BROWSER) {
        occ_panel(c, OCC_RECT(0, bar, c->width, c->height), p.surface, CLR_INVALID, 0);
        occ_panel(c, OCC_RECT(0, bar, c->width, bar + 1), p.border, CLR_INVALID, 0);
    } else {
        occ_panel(c, OCC_RECT(16, bar, c->width - 16, c->height - 16), p.surface, p.border, 12);
        occ_panel(c, OCC_RECT(16, bar, 32, bar + 14), p.surface, CLR_INVALID, 0);
        occ_panel(c, OCC_RECT(16, bar, 33, bar + 1), p.border, CLR_INVALID, 0);
        occ_panel(c, OCC_RECT(16, bar, 17, bar + 14), p.border, CLR_INVALID, 0);
    }

    occ_topbar(s, c, bar);
    const occupation_profile* profile = occ_current_profile(s);
    switch (s->view) {
        case OCC_TASKS: {
            const occupation_task_snapshot* board = s->fixture ? occ_fixture_board() : NULL;
#ifdef OCC_WITH_DATA
            if (s->snapshot && !s->fixture) { board = occupation_data_tasks(s->snapshot); }
#endif
            occ_task_view view = {s->task_view, board, s->task_scroll,
                s->feedback[0] ? s->feedback : NULL,
                s->dragging ? s->pressed.item : SIZE_MAX, s->drop_lane, s->ghost};
            occ_draw_tasks(c, &view);
            break;
        }
        case OCC_DOCS:
            if (s->docs) { occ_docs_draw(s->docs, c); }
            break;
        case OCC_BROWSER:
            occ_browser_tabs(s, c);
            break;
        case OCC_SETTINGS:
            occ_draw_settings(c, profile, s->control, s->font, occ_browser_popup_policy(s, false),
                s->tab_count && s->tabs[s->active_tab]->browser, s->browser_notice);
            break;
        case OCC_ENGAGE:
            occ_draw_engage(c, s->engage);
            if (s->engage == 0) { occ_mail_draw(c, s->mail); }
            if (s->engage == 4) { occ_reminders_draw(c, s->reminders, s->reminder_scroll); }
            break;
        case OCC_CALLS:
            if (!s->fixture) {
                occ_text(c, OCC_RECT(33, 66, c->width - 33, 103),
                    s->calls_notice[0] ? s->calls_notice : L"Loading call controls…",
                    p.muted, c->body_size, FW_NORMAL, DT_LEFT);
            }
            break;
        case OCC_EDITOR:
            occ_text(c, OCC_RECT(33, 66, c->width - 33, 103), L"Development",
                p.ink[OCC_EDITOR], c->body_size + 12, FW_SEMIBOLD, DT_LEFT);
            occ_button(c, OCC_RECT(33, 105, 207, 105 + c->control_height), L"Open GreenC Editor",
                OCC_ACTION_EDITOR, 0, !s->editor_process, false);
            occ_text(c, OCC_RECT(217, 105, c->width - 33, 105 + c->control_height), s->editor_feedback,
                p.muted, c->body_size, FW_NORMAL, DT_LEFT);
            break;
        case OCC_CLOUD:
            occ_text(c, OCC_RECT(33, 66, c->width - 33, 103), L"DevOps / Cloud",
                p.ink[OCC_CLOUD], c->body_size + 12, FW_SEMIBOLD, DT_LEFT);
            if (profile && profile->approved && profile->cloud) {
                occ_button(c, OCC_RECT(33, 105, 158, 105 + c->control_height), L"Open Azure",
                    OCC_ACTION_AZURE, 0, s->devops_resources.azure_url[0] != 0, false);
            }
            if (profile && profile->approved && profile->devops) {
                occ_text(c, OCC_RECT(33, 145, c->width - 33, 176),
                    s->devops_resources.target_count ? L"Approved shell sessions" : L"No approved shell target is available.",
                    p.muted, c->body_size, FW_SEMIBOLD, DT_LEFT);
                i32 span = (c->width - 82) / 2;
                for (size_t i = 0; i < s->devops_resources.target_count; ++i) {
                    i32 x = 33 + (i32)(i % 2) * (span + 8);
                    i32 y = 180 + (i32)(i / 2) * (c->control_height + 6);
                    if (y + c->control_height > c->height - 33) { break; }
                    occ_button(c, OCC_RECT(x, y, x + span, y + c->control_height),
                        s->devops_resources.targets[i].label, OCC_ACTION_SHELL, i, s->online, false);
                }
            }
            break;
        case OCC_VIEW_COUNT:
            break;
    }

    if (s->reminder_notice[0] && s->view != OCC_BROWSER && s->view != OCC_CALLS) {
        i32 y = c->height - 66;
        occ_panel(c, OCC_RECT(30, y, c->width - 30, y + 46), p.panel, p.border, 8);
        occ_text(c, OCC_RECT(44, y, c->width - 225, y + 46), s->reminder_notice,
            p.text, c->body_size, FW_SEMIBOLD, DT_LEFT);
        occ_button(c, OCC_RECT(c->width - 217, y + 7, c->width - 139, y + 39), L"Open",
            OCC_REMINDER_DISPATCH, 0, s->reminder_target[0] != 0, false);
        occ_button(c, OCC_RECT(c->width - 131, y + 7, c->width - 43, y + 39), L"Dismiss",
            OCC_REMINDER_DISMISS, 0, true, false);
    }
}
