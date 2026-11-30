/*
 ** reminders_win32.h - 6 functions.
 ** occ_reminders_create - Read the native reminder collection.
 ** occ_reminders_destroy - Release the collection.
 ** occ_reminders_save - Write reminder settings with Windows DPAPI.
 ** occ_reminders_draw - Paint reminder rows and actions.
 ** occ_reminders_action - Edit one rule or open its destination.
 ** occ_reminders_tick - Advance due reminders.
 ** See also: reminders_store_win32.c, reminders_view_win32.c.
 */
#pragma once
#include "desktop_win32.h"

enum { OCC_REMINDER_EDIT = 40, OCC_REMINDER_OPEN, OCC_REMINDER_TOGGLE, OCC_REMINDER_REMOVE,
       OCC_REMINDER_ADD, OCC_REMINDER_SAVE, OCC_REMINDER_DISMISS, OCC_REMINDER_DISPATCH };

#define OCC_REMINDER_LIMIT 32

typedef struct {
    wchar_t title[97], target[2049];
    u64 deadline;
    u32 minutes;
    u32 enabled;
} occ_reminder;

typedef struct occ_reminders {
    size_t count;
    occ_reminder rows[OCC_REMINDER_LIMIT];
    wchar_t path[MAX_PATH];
    wchar_t status[128];
    bool saved;
} occ_reminders;

occ_reminders* occ_reminders_create(const wchar_t* root, bool fixture);
void occ_reminders_destroy(occ_reminders* reminders);
bool occ_reminders_save(occ_reminders* reminders);
void occ_reminders_draw(occ_canvas* canvas, const occ_reminders* reminders, size_t offset);
void occ_reminders_action(occ_desktop* state, occ_region action);
void occ_reminders_tick(occ_desktop* state);
