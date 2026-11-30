/*
 ** capture_live_win32.h - 3 functions.
 ** occ_capture_active - Save the native workspace with any active web viewport.
 ** occ_capture_closed - Release a pending capture after its controller is destroyed.
 ** occ_write_bmp - Write owned top-down BGRA pixels without resampling.
 ** See also: capture_live_win32.c, screenshot_win32.c.
 */
#pragma once
#include "desktop_win32.h"

bool occ_capture_active(occ_desktop* state, const wchar_t* path, i32 width, i32 height);
void occ_capture_closed(occ_desktop* state, occupation_browser* closed);
bool occ_write_bmp(const wchar_t* path, i32 width, i32 height, const void* pixels);
