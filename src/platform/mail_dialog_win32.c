/*
 ** mail_dialog_win32.c - 3 functions.
 ** occ_mail_control - Create a dialog child with the system GUI font.
 ** occ_mail_prompt_proc - Handle a bounded native text prompt.
 ** occ_mail_prompt - Open a password, message or basic text dialog.
 ** See also: mail_account_actions_win32.c, mail_actions_win32.c.
 */
#include "mail_private_win32.h"

#include <stdlib.h>
#include <wchar.h>

typedef struct {
    const wchar_t* label;
    wchar_t* value;
    size_t capacity;
    bool secret, multiline, readonly;
} occ_mail_prompt_data;

static HWND occ_mail_control(HWND owner, const wchar_t* klass, const wchar_t* title, DWORD style,
    i32 x, i32 y, i32 width, i32 height, i32 id) {
    HWND control = CreateWindowExW(!wcscmp(klass, L"EDIT") ? WS_EX_CLIENTEDGE : 0, klass, title,
        WS_CHILD | WS_VISIBLE | style, x, y, width, height, owner, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(control, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), FALSE);
    return control;
}

static INT_PTR CALLBACK occ_mail_prompt_proc(HWND dialog, UINT message, WPARAM command, LPARAM param) {
    if (message == WM_INITDIALOG) {
        occ_mail_prompt_data* data = (occ_mail_prompt_data*)param;
        SetWindowLongPtrW(dialog, DWLP_USER, param);
        SetWindowTextW(dialog, data->label);
        i32 area = data->multiline ? 265 : 27;
        RECT bounds = {0, 0, 516, area + 62};
        AdjustWindowRectEx(&bounds, (DWORD)GetWindowLongW(dialog, GWL_STYLE), FALSE,
            (DWORD)GetWindowLongW(dialog, GWL_EXSTYLE));
        RECT parent;
        GetWindowRect(GetParent(dialog), &parent);
        i32 width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
        SetWindowPos(dialog, NULL, parent.left + (parent.right - parent.left - width) / 2,
            parent.top + (parent.bottom - parent.top - height) / 2, width, height, SWP_NOZORDER);

        DWORD edit_style = WS_TABSTOP | (data->multiline ? ES_MULTILINE | WS_VSCROLL | ES_WANTRETURN :
            ES_AUTOHSCROLL) | (data->secret ? ES_PASSWORD : 0) | (data->readonly ? ES_READONLY : 0);
        HWND edit = occ_mail_control(dialog, L"EDIT", data->value, edit_style, 12, 10, 492, area, 200);
        SendMessageW(edit, EM_SETLIMITTEXT, data->capacity - 1, 0);
        if (!data->readonly) {
            occ_mail_control(dialog, L"BUTTON", L"Apply", BS_DEFPUSHBUTTON | WS_TABSTOP, 332,
                area + 22, 80, 27, IDOK);
        }

        occ_mail_control(dialog, L"BUTTON", L"Close", WS_TABSTOP, 424, area + 22, 80, 27, IDCANCEL);
        SetFocus(edit);
        if (!data->multiline && !data->readonly) { SendMessageW(edit, EM_SETSEL, 0, -1); }
        return FALSE;
    }

    if (message == WM_COMMAND && LOWORD(command) == IDOK) {
        occ_mail_prompt_data* data = (occ_mail_prompt_data*)GetWindowLongPtrW(dialog, DWLP_USER);
        if (!data->readonly) {
            GetDlgItemTextW(dialog, 200, data->value, (i32)data->capacity);
            EndDialog(dialog, IDOK);
        }

        return TRUE;
    }

    if ((message == WM_COMMAND && LOWORD(command) == IDCANCEL) || message == WM_CLOSE) {
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }

    return FALSE;
}

bool occ_mail_prompt(HWND owner, const wchar_t* label, wchar_t* value, size_t capacity,
    bool secret, bool multiline, bool readonly) {
    #pragma pack(push, 2)
    typedef struct {
        DLGTEMPLATE header;
        WORD menu, klass, title;
    } occ_mail_template;
    #pragma pack(pop)
    _Alignas(DWORD) occ_mail_template style = {0};
    style.header.style = DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    style.header.cx = 260;
    style.header.cy = 45;
    occ_mail_prompt_data data = {label, value, capacity, secret, multiline, readonly};

    return DialogBoxIndirectParamW(GetModuleHandleW(NULL), &style.header, owner, occ_mail_prompt_proc,
        (LPARAM)&data) == IDOK;
}
