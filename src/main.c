/*
 ** main.c - 1 function.
 ** main - Start the native Occupation workspace.
 ** See also: occupation.h, workspace_win32.c.
 */
#include "occupation.h"

int main(int argc, char** argv) {
    return occ_workspace_run(argc, argv);
}
