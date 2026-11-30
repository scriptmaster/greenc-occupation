/*
 ** mail_curl_win32.h - 2 functions.
 ** occ_mail_curl - Invoke Windows curl with config and payload over private pipes.
 ** occ_mail_message - Build the RFC 5322 text message sent through standard input.
 ** See also: mail_curl_win32.c, mail_mime_win32.c.
 */
#pragma once

#include "mail_private_win32.h"

bool occ_mail_curl(const char* config, const char* payload, char* output, size_t max_bytes);
char* occ_mail_message(const occ_mail_job* job);
