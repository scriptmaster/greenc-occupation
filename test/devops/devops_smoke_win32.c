/*
 ** devops_smoke_win32.c - 2 functions.
 ** check_catalog - Check that resource URLs and IDs stay in their authorized scopes.
 ** wmain - Run the native terminal transport against a synthetic loopback broker.
 ** See also: occupation_devops.h, devops_smoke.py.
 */

#include "devops_internal_win32.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool check_catalog(void) {
    static const char valid[] = "{\"azureUrl\":\"https://portal.azure.com/#view/X\",\"shells\":["
        "{\"id\":\"local-fixture\",\"label\":\"Loopback\"},{\"id\":\"../escape\",\"label\":\"Bad\"},"
        "{\"id\":\"local-fixture\",\"label\":\"Duplicate\"}]}";
    occupation_devops_resources parsed;
    return occ_devops_parse_resources(valid, true, true, &parsed) && parsed.target_count == 1 &&
        wcscmp(parsed.azure_url, L"https://portal.azure.com/#view/X") == 0 &&
        strcmp(parsed.targets[0].id, "local-fixture") == 0 &&
        occ_devops_parse_resources(valid, false, true, &parsed) && !*parsed.azure_url &&
        occ_devops_parse_resources(valid, true, false, &parsed) && !parsed.target_count &&
        occ_devops_parse_resources("{\"azureUrl\":\"https://someone@portal.azure.com/\"}", true, false, &parsed) &&
        !*parsed.azure_url && !occ_devops_shell_start(NULL, &parsed, 0);
}

int wmain(int argc, wchar_t** argv) {
    char token[OCCUPATION_ACCESS_TOKEN_CAPACITY];
    wchar_t* end;
    unsigned long port;
    char transcript[256];
    ULONGLONG deadline, closed_at;
    bool sent = false, seen = false, cleaned;
    occupation_devops_shell* shell;
    if (argc != 2 || !check_catalog()) {
        return 2;
    }

    port = wcstoul(argv[1], &end, 10);
    if (*end || !port || port > 65535) {
        return 2;
    }

    memset(token, 'A', sizeof(token) - 1);
    token[sizeof(token) - 1] = '\0';
    shell = devops_shell_create(L"127.0.0.1", (INTERNET_PORT)port, false, "local-fixture", "fixture-installation", token);
    SecureZeroMemory(token, sizeof(token));
    if (!shell) {
        return 2;
    }

    deadline = GetTickCount64() + 9000;
    while (GetTickCount64() < deadline && occ_devops_shell_status(shell) != OCC_DEVOPS_ERROR) {
        occ_devops_shell_output(shell, transcript, sizeof(transcript));
        if (!sent && strstr(transcript, "Ready")) {
            sent = !occ_devops_shell_send(shell, "first\nsecond") &&
                occ_devops_shell_send(shell, "fixture input");
        }
        if (sent && strstr(transcript, "Ready \xe2\x9c\x93") && strstr(transcript, "Input received")) {
            seen = true;
            break;
        }

        Sleep(20);
    }

    occ_devops_shell_revalidate(shell, NULL);
    cleaned = occ_devops_shell_status(shell) == OCC_DEVOPS_DISCONNECTED &&
        !occ_devops_shell_output(shell, transcript, sizeof(transcript)) &&
        !occ_devops_shell_send(shell, "must not send");
    closed_at = GetTickCount64();
    occ_devops_shell_destroy(shell);
    if (!seen || !cleaned || GetTickCount64() - closed_at > 2500) {
        fputs("Shell fixture failed on transport, send gating, or grant cancellation.\n", stderr);
        return 1;
    }

    puts("Developer catalog, async WinHTTP shell duplex and grant revocation passed.");

    return 0;
}
