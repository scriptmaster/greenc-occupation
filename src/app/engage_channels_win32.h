/*
 ** engage_channels_win32.h - 3 functions.
 ** occ_engage_update - Apply policy and lay out a dedicated chat controller.
 ** occ_engage_refresh - Overwrite the current company-policy lease.
 ** occ_engage_close - Release all chat controllers.
 ** See also: engage_channels_win32.c, occupation_data.h.
 */
#pragma once
#include "desktop_win32.h"

void occ_engage_update(occ_desktop* state);
void occ_engage_refresh(occ_desktop* state);
void occ_engage_close(occ_desktop* state);
