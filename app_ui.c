#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "app_ui.h"

#ifndef APP_LOGOUT_REMINDER_TEXT
#define APP_LOGOUT_REMINDER_TEXT \
    "Remember to export and wipe your username before you log out."
#endif

typedef struct WorkerTask {
    AppWindow* app;
    int task_type;
    int trade_index;
    char str1[256];
    char str2[256];
    char str3[256];
    struct WorkerTask* next;
} WorkerTask;

CRITICAL_SECTION g_node_cs;
static CRITICAL_SECTION g_queue_cs;
static WorkerTask* g_q_head = NULL;
static WorkerTask* g_q_tail = NULL;
static int g_worker_active = 0;

static StarMap3D* g_map3d = NULL;
static char g_selected_user[64] = { 0 };
static char g_selected_file[128] = { 0 };
static char g_logoff_code[32] = { 0 };
static WNDPROC g_orig_edit_proc = NULL;

static void trim_ws(char* s) {
    size_t len;
    size_t start = 0;

    if (!s) {
        return;
    }

    while (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n') {
        start++;
    }
    if (start > 0) {
        memmove(s, s + start, strlen(s + start) + 1);
    }

    len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
}

static void append_log_box(HWND hwnd, const char* text) {
    char existing[4096] = { 0 };
    char combined[4400] = { 0 };
    HWND hBox;

    if (!hwnd || !IsWindow(hwnd) || !text || !text[0]) {
        return;
    }
    hBox = GetDlgItem(hwnd, IDC_EDIT_LOG_CODE);
    if (!hBox || !IsWindow(hBox)) {
        return;
    }

    GetWindowTextA(hBox, existing, sizeof(existing));
    if (existing[0]) {
        snprintf(combined, sizeof(combined), "%s\r\n%s", existing, text);
    } else {
        snprintf(combined, sizeof(combined), "%s", text);
    }
    SetWindowTextA(hBox, combined);
    SendMessageA(hBox, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
    SendMessageA(hBox, EM_SCROLLCARET, 0, 0);
}
static int delete_user_uploads_locked(StarMapNode* n) {
    int removed = 0;
    int w = 0;
    int i;

    if (!n || !n->alias[0]) {
        return 0;
    }

    for (i = 0; i < n->upload_count; ++i) {
        char copy[SM_STR_LEN];
        char* pipe;
        snprintf(copy, sizeof(copy), "%s", n->uploads[i]);
        pipe = strchr(copy, '|');
        if (pipe) {
            *pipe = '\0';
        }
        trim_ws(copy);
        if (_stricmp(copy, n->alias) == 0) {
            removed++;
        } else {
            if (w != i) {
                snprintf(n->uploads[w], SM_STR_LEN, "%s", n->uploads[i]);
            }
            w++;
        }
    }
    n->upload_count = w;
    return removed;
}

typedef struct {
    int  expected_num;
    int  verified;
    HWND hEdit;
    HWND hDlg;
} SaveVerifyDlgData;

static LRESULT CALLBACK SaveVerifyDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SaveVerifyDlgData* d = (SaveVerifyDlgData*)GetWindowLongPtrA(hwnd, GWLP_USERDATA);

    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTA* cs = (CREATESTRUCTA*)lParam;
        char label_txt[160];
        HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HWND hLbl, hBtnOk, hBtnCancel;

        d = (SaveVerifyDlgData*)cs->lpCreateParams;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)d);

        snprintf(label_txt, sizeof(label_txt),
                 "Enter random verification number %d to save to server:",
                 d->expected_num);

        hLbl = CreateWindowA("STATIC", label_txt, WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
            16, 14, 344, 22, hwnd, NULL, NULL, NULL);

        d->hEdit = CreateWindowA("EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER | ES_AUTOHSCROLL,
            16, 44, 344, 26, hwnd, (HMENU)101, NULL, NULL);

        hBtnOk = CreateWindowA("BUTTON", "Save to Public", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            152, 82, 118, 28, hwnd, (HMENU)IDOK, NULL, NULL);
        hBtnCancel = CreateWindowA("BUTTON", "Cancel", WS_CHILD | WS_VISIBLE,
            278, 82, 82, 28, hwnd, (HMENU)IDCANCEL, NULL, NULL);


        SendMessageA(hLbl, WM_SETFONT, (WPARAM)hf, TRUE);
        SendMessageA(d->hEdit, WM_SETFONT, (WPARAM)hf, TRUE);
        SendMessageA(hBtnOk, WM_SETFONT, (WPARAM)hf, TRUE);
        SendMessageA(hBtnCancel, WM_SETFONT, (WPARAM)hf, TRUE);
        SetFocus(d->hEdit);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK && d) {
            char buf[32] = { 0 };
            GetWindowTextA(d->hEdit, buf, sizeof(buf));
            trim_ws(buf);
            if (buf[0] != '\0' && atoi(buf) == d->expected_num) {
                d->verified = 1;
            } else {
                MessageBoxA(hwnd, "Incorrect number. Save to server cancelled.",
                            "HAVOK // Verification", MB_OK | MB_ICONWARNING);
            }
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDCANCEL) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static int prompt_save_number_box(HWND parent) {
    WNDCLASSA wc = { 0 };
    SaveVerifyDlgData d = { 0 };
    RECT rcParent;
    int dlgW = 392, dlgH = 156;
    int posX = 240, posY = 240;
    MSG msg;

    d.expected_num = 1000 + (int)((GetTickCount64() ^ (ULONGLONG)GetCurrentProcessId()) % 9000);
    d.verified = 0;

    wc.lpfnWndProc   = SaveVerifyDlgProc;
    wc.hInstance     = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "HavokSaveNumInputBox";
    RegisterClassA(&wc);

    if (IsWindow(parent) && GetWindowRect(parent, &rcParent)) {
        posX = rcParent.left + ((rcParent.right - rcParent.left) - dlgW) / 2;
        posY = rcParent.top + ((rcParent.bottom - rcParent.top) - dlgH) / 2;
    }

    if (IsWindow(parent)) EnableWindow(parent, FALSE);
    d.hDlg = CreateWindowExA(
        WS_EX_DLGMODALFRAME,
        wc.lpszClassName,
        "HAVOK // Save to Public Server",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        posX, posY, dlgW, dlgH,
        parent, NULL, wc.hInstance, &d
    );

    while (IsWindow(d.hDlg) && GetMessageA(&msg, NULL, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            SendMessageA(d.hDlg, WM_COMMAND, IDOK, 0);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            SendMessageA(d.hDlg, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    if (IsWindow(parent)) {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }
    return d.verified;
}

static void execute_delete_and_sync_locked(StarMapNode* n, char* status_out, size_t status_sz) {
    char sync_msg[256] = { 0 };
    int del_cnt = delete_user_uploads_locked(n);
    n->Logout(n);
    n->Sync(n, sync_msg, sizeof(sync_msg));
    if (status_out && status_sz > 0) {
        snprintf(status_out, status_sz,
                 "[HAVOK] Deleted %d user file record(s) (%s).", del_cnt, sync_msg);
    }
}

static void execute_save_and_sync_locked(StarMapNode* n, char* status_out, size_t status_sz) {
    char sync_msg[256] = { 0 };
    n->Logout(n);
    n->Sync(n, sync_msg, sizeof(sync_msg));
    if (status_out && status_sz > 0) {
        snprintf(status_out, status_sz,
                 "[HAVOK] Saved files to public server (%s).", sync_msg);
    }
}

int AppUI_PromptSaveNumberBox(HWND parent) {
    WNDCLASSA wc = { 0 };
    SaveVerifyDlgData d = { 0 };
    RECT rcParent;
    int dlgW = 392, dlgH = 156;
    int posX = 240, posY = 240;
    MSG msg;

    d.expected_num = 1000 + (int)((GetTickCount64() ^ (ULONGLONG)GetCurrentProcessId()) % 9000);
    d.verified = 0;

    wc.lpfnWndProc   = SaveVerifyDlgProc;
    wc.hInstance     = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "HavokSaveNumInputBox";
    RegisterClassA(&wc);

    if (IsWindow(parent) && GetWindowRect(parent, &rcParent)) {
        posX = rcParent.left + ((rcParent.right - rcParent.left) - dlgW) / 2;
        posY = rcParent.top + ((rcParent.bottom - rcParent.top) - dlgH) / 2;
    }

    if (IsWindow(parent)) EnableWindow(parent, FALSE);
    d.hDlg = CreateWindowExA(
        WS_EX_DLGMODALFRAME,
        wc.lpszClassName,
        "HAVOK // Save to Public Server",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        posX, posY, dlgW, dlgH,
        parent, NULL, wc.hInstance, &d
    );

    while (IsWindow(d.hDlg) && GetMessageA(&msg, NULL, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            SendMessageA(d.hDlg, WM_COMMAND, IDOK, 0);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            SendMessageA(d.hDlg, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    if (IsWindow(parent)) {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }
    return d.verified;
}

/* Executes Delete or Save-to-Public immediately and pushes state to server */
void AppUI_RunSaveOrDeleteNow(AppWindow* app, int delete_mode, char* status_out, size_t status_sz) {
    StarMapNode* n;
    char tmp_status[256] = { 0 };

    if (!app || !app->node) {
        return;
    }
    n = app->node;

    EnterCriticalSection(&g_node_cs);
    if (delete_mode) {
        int del_cnt = delete_user_uploads_locked(n);
        n->Logout(n);
        n->Sync(n, tmp_status, sizeof(tmp_status));
        if (status_out && status_sz > 0) {
            snprintf(status_out, status_sz,
                     "[HAVOK] Deleted %d file(s) & synced server (%s).", del_cnt, tmp_status);
        }
    } else {
        n->Logout(n);
        n->Sync(n, tmp_status, sizeof(tmp_status));
        if (status_out && status_sz > 0) {
            snprintf(status_out, status_sz,
                     "[HAVOK] Saved files to public server (%s).", tmp_status);
        }
    }
    LeaveCriticalSection(&g_node_cs);
}



static LRESULT CALLBACK SubclassEditEnterProc(HWND hEdit, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        HWND hParent = GetParent(hEdit);
        int id = GetDlgCtrlID(hEdit);
        int btn_id = 0;

        if (id == IDC_ALIAS) {
            btn_id = IDC_BTN_LOGIN;
        } else if (id == IDC_EDIT_CHAT_MSG) {
            btn_id = IDC_BTN_SEND_CHAT;
        } else if (id == IDC_EDIT_IM_MSG) {
            btn_id = IDC_BTN_SEND_IM;
        } else if (id == IDC_EDIT_TRADE_TITLE || id == IDC_EDIT_TRADE_RAW) {
            btn_id = IDC_BTN_POST_TRADE;
        } else if (id == IDC_EDIT_LOG_CODE) {
            btn_id = IDC_BTN_SAVE_PUBLIC;
        }

        if (btn_id != 0 && hParent && IsWindow(hParent)) {
            SendMessageA(hParent, WM_COMMAND, MAKEWPARAM(btn_id, BN_CLICKED),
                         (LPARAM)GetDlgItem(hParent, btn_id));
            return 0;
        }
    }
    if (msg == WM_CHAR && wp == '\r') {
        int id = GetDlgCtrlID(hEdit);
        if (id == IDC_ALIAS || id == IDC_EDIT_CHAT_MSG || id == IDC_EDIT_IM_MSG ||
            id == IDC_EDIT_TRADE_TITLE || id == IDC_EDIT_TRADE_RAW || id == IDC_EDIT_LOG_CODE) {
            return 0;
        }
    }
    return CallWindowProcA(g_orig_edit_proc, hEdit, msg, wp, lp);
}

static BOOL CALLBACK attach_enter_hook_proc(HWND hChild, LPARAM lp) {
    char cls[32] = { 0 };
    (void)lp;
    GetClassNameA(hChild, cls, sizeof(cls));
    if (_stricmp(cls, "Edit") == 0) {
        WNDPROC cur = (WNDPROC)GetWindowLongPtrA(hChild, GWLP_WNDPROC);
        if (cur != SubclassEditEnterProc) {
            if (g_orig_edit_proc == NULL) {
                g_orig_edit_proc = cur;
            }
            SetWindowLongPtrA(hChild, GWLP_WNDPROC, (LONG_PTR)SubclassEditEnterProc);
        }
    }
    return TRUE;
}

static int is_trade_room(AppWindow* app) {
    if (!app || !app->node) {
        return 0;
    }
    return (strstr(app->node->current_room, "Trade Room") != NULL);
}

int AppUI_HasDuplicateName(const char* candidate, const char* const* items, int count) {
    char clean_cand[128];
    char clean_item[128];
    int i;

    if (!candidate || !items || count <= 0) {
        return 0;
    }

    snprintf(clean_cand, sizeof(clean_cand), "%s", candidate);
    trim_ws(clean_cand);
    if (clean_cand[0] == '\0') {
        return 0;
    }

    for (i = 0; i < count; ++i) {
        if (!items[i]) {
            continue;
        }
        snprintf(clean_item, sizeof(clean_item), "%s", items[i]);
        trim_ws(clean_item);
        if (clean_item[0] != '\0' && _stricmp(clean_cand, clean_item) == 0) {
            return 1;
        }
    }

    return 0;
}

int AppUI_HasDuplicateItem(const char* candidate, const char (*items)[SM_STR_LEN], int count) {
    char clean_cand[SM_STR_LEN];
    char clean_item[SM_STR_LEN];
    int i;

    if (!candidate || !items || count <= 0) {
        return 0;
    }

    snprintf(clean_cand, sizeof(clean_cand), "%s", candidate);
    trim_ws(clean_cand);
    if (clean_cand[0] == '\0') {
        return 0;
    }

    for (i = 0; i < count; ++i) {
        snprintf(clean_item, sizeof(clean_item), "%s", items[i]);
        trim_ws(clean_item);
        if (clean_item[0] != '\0' && _stricmp(clean_cand, clean_item) == 0) {
            return 1;
        }
    }

    return 0;
}

static void focus_log_code_input(AppWindow* app) {
    HWND hEdit;
    if (!app || !IsWindow(app->hwnd)) {
        return;
    }
    hEdit = GetDlgItem(app->hwnd, IDC_EDIT_LOG_CODE);
    if (hEdit && IsWindow(hEdit)) {
        SetFocus(hEdit);
        SendMessageA(hEdit, EM_SETSEL, 0, -1);
    }
}



void AppUI_Init(void) {
    InitializeCriticalSection(&g_node_cs);
    InitializeCriticalSection(&g_queue_cs);
    g_map3d = StarMap3D_Create(16, 92, 596, 778);
}


void AppUI_Free(void) {
    WorkerTask* cur;

    EnterCriticalSection(&g_queue_cs);
    cur = g_q_head;
    while (cur != NULL) {
        WorkerTask* nxt = cur->next;
        free(cur);
        cur = nxt;
    }
    g_q_head = NULL;
    g_q_tail = NULL;
    LeaveCriticalSection(&g_queue_cs);

    if (g_map3d != NULL) {
        g_map3d->Destroy(g_map3d);
        g_map3d = NULL;
    }
    SecureZeroMemory(g_selected_user, sizeof(g_selected_user));
    SecureZeroMemory(g_selected_file, sizeof(g_selected_file));
    SecureZeroMemory(g_logoff_code, sizeof(g_logoff_code));
    DeleteCriticalSection(&g_queue_cs);
    DeleteCriticalSection(&g_node_cs);
}

void AppUI_GetDownloadsDir(char* dir_out, size_t dir_sz) {
    char* slash;

    if (!dir_out || dir_sz == 0) {
        return;
    }

    GetModuleFileNameA(NULL, dir_out, (DWORD)dir_sz);
    slash = strrchr(dir_out, 0x5C);
    if (slash) {
        *slash = '\0';
    }
    strcat_s(dir_out, dir_sz, "\\downloads");
    CreateDirectoryA(dir_out, NULL);
}

void AppUI_SpawnNewInstance(void) {
    char exe[MAX_PATH];
    char cmd[MAX_PATH + 16];
    STARTUPINFOA si;
    PROCESS_INFORMATION proc_info;

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&proc_info, 0, sizeof(proc_info));

    GetModuleFileNameA(NULL, exe, MAX_PATH);
    snprintf(cmd, sizeof(cmd), "%c%s%c", 0x22, exe, 0x22);
    if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &proc_info)) {
        CloseHandle(proc_info.hProcess);
        CloseHandle(proc_info.hThread);
    }
}

static WorkerTask* pop_next_task(void) {
    WorkerTask* t = NULL;
    EnterCriticalSection(&g_queue_cs);
    if (g_q_head != NULL) {
        t = g_q_head;
        g_q_head = t->next;
        if (g_q_head == NULL) {
            g_q_tail = NULL;
        }
        t->next = NULL;
        g_worker_active = 1;
    } else {
        g_worker_active = 0;
    }
    LeaveCriticalSection(&g_queue_cs);
    return t;
}


static DWORD WINAPI NetworkWorkerProc(LPVOID param) {
    WorkerTask* t = (WorkerTask*)param;

    (void)param;
    while ((t = pop_next_task()) != NULL) {
        WorkerResult* res = (WorkerResult*)calloc(1, sizeof(WorkerResult));
        StarMapNode* n = (t->app) ? t->app->node : NULL;

        if (res != NULL && n != NULL) {
            res->task_type = t->task_type;
            EnterCriticalSection(&g_node_cs);

            switch (t->task_type) {
                case TASK_SYNC:
                    res->ok = n->Sync(n, res->status, sizeof(res->status));
                    break;
                case TASK_LOGIN:
                    res->ok = n->Login(n, t->str1, res->status, sizeof(res->status));
                    break;
                case TASK_SEND_CHAT:
                    res->ok = n->SendChat(n, t->str1, res->status, sizeof(res->status));
                    break;
                case TASK_SEND_IM:
                    res->ok = n->SendWhisper(n, t->str1, t->str2, res->status, sizeof(res->status));
                    break;
                case TASK_UPLOAD_FILE:
                    res->ok = n->UploadAndRecordFile(
                        n, t->str1, res->extra_url, sizeof(res->extra_url),
                        res->status, sizeof(res->status)
                    );
                    break;
                case TASK_POST_TRADE:
                    res->ok = n->PublishTrade(
                        n, t->str1, t->str2, t->str3, res->status, sizeof(res->status)
                    );
                    break;
                case TASK_REPLY_TRADE:
                    res->ok = n->ReplyTrade(
                        n, t->trade_index, t->str1, res->status, sizeof(res->status)
                    );
                    break;
                case TASK_DL_TRADE:
                    res->ok = n->DownloadTrade(
                        n, t->trade_index, t->str1, res->status, sizeof(res->status)
                    );
                    break;
                case TASK_LOGOUT_KEEP:
                    execute_save_and_sync_locked(n, res->status, sizeof(res->status));
                    res->ok = 1;
                    break;
                case TASK_LOGOUT_DELETE:
                    execute_delete_and_sync_locked(n, res->status, sizeof(res->status));
                    res->ok = 1;
                    break;
                default:
                    break;
            }

            LeaveCriticalSection(&g_node_cs);
        }

        if (res != NULL && t->app && IsWindow(t->app->hwnd)) {
            PostMessageA(t->app->hwnd, WM_APP_NET_DONE, 0, (LPARAM)res);
        } else {
            free(res);
        }
        free(t);
    }

    return 0;
}





int AppUI_PromptLogoutReminder(AppWindow* app, int wipe_username) {
    int choice;

    if (!app || !app->node) {
        return 1;
    }

    choice = MessageBoxA(
        app->hwnd,
        "Do you want to DELETE your public files before exiting?\n\n"
        "Yes = Delete files and exit\n"
        "No = Enter verification number, Save to Public, and exit\n"
        "Cancel = Stay in HAVOK",
        "HAVOK // Exit Confirmation",
        MB_YESNOCANCEL | MB_ICONQUESTION
    );

    if (choice == IDCANCEL) {
        return 0;
    }

    if (choice == IDYES) {
        EnterCriticalSection(&g_node_cs);
        execute_delete_and_sync_locked(app->node, NULL, 0);
        if (wipe_username) {
            SecureZeroMemory(app->node->alias, sizeof(app->node->alias));
            app->node->is_logged_in = 0;
        }
        LeaveCriticalSection(&g_node_cs);
        if (wipe_username) {
            SecureZeroMemory(g_selected_user, sizeof(g_selected_user));
        }
        return 1;
    }

    /* choice == IDNO: show the same random-number Windows input box before saving & exiting */
    if (!prompt_save_number_box(app->hwnd)) {
        return 0; /* Wrong code or cancelled -> do not close */
    }

    EnterCriticalSection(&g_node_cs);
    execute_save_and_sync_locked(app->node, NULL, 0);
    if (wipe_username) {
        SecureZeroMemory(app->node->alias, sizeof(app->node->alias));
        app->node->is_logged_in = 0;
    }
    LeaveCriticalSection(&g_node_cs);
    if (wipe_username) {
        SecureZeroMemory(g_selected_user, sizeof(g_selected_user));
    }
    return 1;
}

int AppUI_QueueTask(AppWindow* app, int type, int trade_idx,
                    const char* s1, const char* s2, const char* s3, int silent) {
    WorkerTask* t;
    HANDLE hThread;
    int start_thread = 0;

    if (!app || !app->node) {
        return 0;
    }

    if (IsWindow(app->hwnd)) {
        EnumChildWindows(app->hwnd, attach_enter_hook_proc, 0);
    }

    if (type == TASK_LOGIN && s1 && s1[0] != '\0') {
        int dup_found = 0;
        EnterCriticalSection(&g_node_cs);
        if (app->node->is_logged_in &&
            AppUI_HasDuplicateItem(s1, (const char (*)[SM_STR_LEN])&app->node->alias, 1)) {
            dup_found = 1;
        }
        if (!dup_found && app->node->other_user_count > 0) {
            int i;
            for (i = 0; i < app->node->other_user_count; ++i) {
                if (AppUI_HasDuplicateItem(s1, (const char (*)[SM_STR_LEN])&app->node->other_users[i], 1)) {
                    dup_found = 1;
                    break;
                }
            }
        }
        LeaveCriticalSection(&g_node_cs);

        if (dup_found) {
            if (!silent && IsWindow(app->hwnd)) {
                SetDlgItemTextA(app->hwnd, IDC_BANNER, "Duplicate username rejected.");
                append_log_box(app->hwnd, "Duplicate username rejected.");
            }
            return 0;
        }
    }

    if (type == TASK_LOGOUT_KEEP && !silent) {
        if (!prompt_save_number_box(app->hwnd)) {
            append_log_box(app->hwnd, "[HAVOK] Save to public cancelled.");
            return 0;
        }
    }

    t = (WorkerTask*)calloc(1, sizeof(WorkerTask));
    if (t == NULL) {
        return 0;
    }

    t->app = app;
    t->task_type = type;
    t->trade_index = trade_idx;
    if (s1) snprintf(t->str1, sizeof(t->str1), "%s", s1);
    if (s2) snprintf(t->str2, sizeof(t->str2), "%s", s2);
    if (s3) snprintf(t->str3, sizeof(t->str3), "%s", s3);

    EnterCriticalSection(&g_queue_cs);
    if (silent && (g_worker_active || g_q_head != NULL)) {
        LeaveCriticalSection(&g_queue_cs);
        free(t);
        return 0;
    }
    if (g_q_tail != NULL) {
        g_q_tail->next = t;
        g_q_tail = t;
    } else {
        g_q_head = t;
        g_q_tail = t;
    }
    if (!g_worker_active) {
        g_worker_active = 1;
        start_thread = 1;
    }
    LeaveCriticalSection(&g_queue_cs);

    if (start_thread) {
        hThread = CreateThread(NULL, 0, NetworkWorkerProc, NULL, 0, NULL);
        if (hThread == NULL) {
            EnterCriticalSection(&g_queue_cs);
            g_q_head = NULL;
            g_q_tail = NULL;
            g_worker_active = 0;
            LeaveCriticalSection(&g_queue_cs);
            free(t);
            return 0;
        }
        CloseHandle(hThread);
    }

    return 1;
}

static void place_on_sphere(int idx, int total, float radius, float phase,
                            float* out_x, float* out_y, float* out_z) {
    float n = (float)(total > 0 ? total : 1);
    float t = ((float)idx + 0.5f) / n;
    float y_norm = 1.0f - (2.0f * t);
    float ring_r = sqrtf(fmaxf(0.0f, 1.0f - (y_norm * y_norm)));
    float theta = ((float)idx * 2.39996323f) + phase;

    *out_x = cosf(theta) * ring_r * radius;
    *out_y = y_norm * radius;
    *out_z = sinf(theta) * ring_r * radius;
}

static void rebuild_3d_scene_locked(AppWindow* app) {
    StarMapNode* n = app->node;
    int user_files[SM_MAX_ITEMS];
    int file_count = 0;
    const char* rooms[4] = {
        "Lobby: General",
        "Lobby: Tech & C",
        "Lobby: Gaming",
        "Trade Room (RSS Blog)"
    };
    const char* room_tags[4] = { "CHAT LOBBY", "DEV LOBBY", "GAME LOBBY", "RSS TRADE" };

    if (g_map3d == NULL || n == NULL) {
        return;
    }
    g_map3d->Clear(g_map3d);

    g_map3d->AddNode(
        g_map3d, SM3D_KIND_CORE, 0, 0.0f, 0.0f, 0.0f, 16.0f,
        n->is_logged_in ? RGB(50, 230, 140) : RGB(115, 125, 145),
        n->is_logged_in,
        n->is_logged_in ? n->alias : "Offline Ship",
        n->current_room,
        ""
    );

    for (int i = 0; i < n->other_user_count; ++i) {
        float ux, uy, uz;
        int active = (_stricmp(g_selected_user, n->other_users[i]) == 0);
        place_on_sphere(i, n->other_user_count, 115.0f, 0.25f, &ux, &uy, &uz);
        g_map3d->AddNode(
            g_map3d, SM3D_KIND_USER, i, ux, uy, uz, 10.0f,
            RGB(45, 220, 245), active, n->other_users[i], "PILOT [CLICK TO IM]", n->other_users[i]
        );
    }

    for (int i = 0; i < n->upload_count && file_count < SM_MAX_ITEMS; ++i) {
        char copy[SM_STR_LEN];
        char* p1;
        snprintf(copy, sizeof(copy), "%s", n->uploads[i]);
        p1 = strchr(copy, '|');
        if (p1 != NULL) {
            *p1 = '\0';
            if (!n->is_logged_in || _stricmp(copy, n->alias) == 0) {
                user_files[file_count++] = i;
            }
        }
    }

    for (int k = 0; k < file_count; ++k) {
        int raw_idx = user_files[k];
        char copy[SM_STR_LEN];
        char* p1;
        char* p2;
        snprintf(copy, sizeof(copy), "%s", n->uploads[raw_idx]);
        p1 = strchr(copy, '|');
        p2 = p1 ? strchr(p1 + 1, '|') : NULL;
        if (p1 != NULL && p2 != NULL) {
            float fx, fy, fz;
            int active;
            *p1 = '\0';
            *p2 = '\0';
            active = (strcmp(g_selected_file, p2 + 1) == 0);
            place_on_sphere(k, file_count, 178.0f, 1.35f, &fx, &fy, &fz);
            g_map3d->AddNode(
                g_map3d, SM3D_KIND_FILE, raw_idx, fx, fy, fz, 8.5f,
                RGB(250, 200, 65), active, p1 + 1, "FILE [CLICK TO ATTACH]", p2 + 1
            );
        }
    }

    for (int i = 0; i < 4; ++i) {
        float lx, ly, lz;
        int active = (strcmp(n->current_room, rooms[i]) == 0);
        COLORREF col = (i == 3) ? RGB(245, 145, 45) : RGB(65, 150, 255);
        place_on_sphere(i, 4, 240.0f, 2.40f, &lx, &ly, &lz);
        g_map3d->AddNode(
            g_map3d, SM3D_KIND_LOBBY, i, lx, ly, lz, 14.0f,
            col, active, rooms[i], room_tags[i], rooms[i]
        );
    }
}

void AppUI_PaintStarMap(AppWindow* app, HDC hdc) {
    if (g_map3d == NULL || !app || !app->node) {
        return;
    }

    if (TryEnterCriticalSection(&g_node_cs)) {
        rebuild_3d_scene_locked(app);
        LeaveCriticalSection(&g_node_cs);
    } else if (g_map3d->node_count == 0) {
        g_map3d->AddNode(
            g_map3d, SM3D_KIND_CORE, 0, 0.0f, 0.0f, 0.0f, 16.0f,
            RGB(115, 125, 145), 0, "Syncing Sector...", "BUFFERING", ""
        );
    }

    g_map3d->Render(g_map3d, hdc);
}

void AppUI_OnMouseDown(AppWindow* app, int button, int mx, int my) {
    if (g_map3d != NULL && app) {
        g_map3d->OnMouseDown(g_map3d, button, mx, my);
        SetCapture(app->hwnd);
    }
}

void AppUI_OnMouseMove(AppWindow* app, int mx, int my) {
    if (g_map3d != NULL && app) {
        g_map3d->OnMouseMove(g_map3d, mx, my);
        InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
    }
}

void AppUI_OnMouseUp(AppWindow* app, int button, int mx, int my) {
    StarNode3D hit;
    ReleaseCapture();
    if (g_map3d != NULL && app && g_map3d->OnMouseUp(g_map3d, button, mx, my, &hit)) {
        if (hit.kind == SM3D_KIND_LOBBY) {
            if (TryEnterCriticalSection(&g_node_cs)) {
                snprintf(app->node->current_room, sizeof(app->node->current_room), "%s", hit.payload);
                LeaveCriticalSection(&g_node_cs);
                AppUI_SwitchRoomMode(app);
            }
        } else if (hit.kind == SM3D_KIND_USER) {
            char im_lbl[128];
            snprintf(g_selected_user, sizeof(g_selected_user), "%s", hit.label);
            snprintf(im_lbl, sizeof(im_lbl), "Private IMs (Target: %s):", g_selected_user);
            SetDlgItemTextA(app->hwnd, IDC_IM_LABEL, im_lbl);
            InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
        } else if (hit.kind == SM3D_KIND_FILE) {
            char msg[256];
            snprintf(g_selected_file, sizeof(g_selected_file), "%s", hit.payload);
            SetDlgItemTextA(app->hwnd, IDC_EDIT_ATTACH_URL, g_selected_file);
            snprintf(msg, sizeof(msg), "Attached 3D file star: %s", hit.label);
            SetDlgItemTextA(app->hwnd, IDC_BANNER, msg);
            append_log_box(app->hwnd, msg);
            InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
        }
    }
}

void AppUI_OnMouseWheel(AppWindow* app, int delta) {
    if (g_map3d != NULL && app) {
        g_map3d->OnMouseWheel(g_map3d, delta);
        InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
    }
}

void AppUI_ResetCamera(AppWindow* app) {
    if (g_map3d != NULL && app) {
        g_map3d->ResetCamera(g_map3d);
        InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
    }
}

void AppUI_AdjustDimmer(AppWindow* app, float delta) {
    if (g_map3d != NULL && app) {
        g_map3d->SetBrightness(g_map3d, g_map3d->brightness + delta);
        InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
    }
}

void AppUI_SetFilter(AppWindow* app, int filter_mode) {
    if (g_map3d != NULL && app) {
        g_map3d->SetFilter(g_map3d, filter_mode);
        InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
    }
}

void AppUI_SetSearch(AppWindow* app, const char* query) {
    if (g_map3d != NULL && app) {
        g_map3d->SetSearch(g_map3d, query);
        InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
    }
}

static void render_trade_internal(AppWindow* app, int idx) {
    StarMapNode* n = app->node;
    HWND hView = GetDlgItem(app->hwnd, IDC_EDIT_TRADE_VIEW);
    char copy[SM_STR_LEN];
    char view_buf[8192];
    char* id;
    char* author;
    char* title;
    char* raw;
    char* url;
    size_t pos = 0;

    if (idx < 0 || idx >= n->trade_count) {
        SetWindowTextA(hView, "Click a Trade Post above to read its content, attachment, and replies.");
        return;
    }

    snprintf(copy, sizeof(copy), "%s", n->trades[idx]);
    id     = copy;
    author = strchr(id, '|');     if (!author) return; *author++ = '\0';
    title  = strchr(author, '|'); if (!title)  return; *title++  = '\0';
    raw    = strchr(title, '|');  if (!raw)    return; *raw++    = '\0';
    url    = strchr(raw, '|');    if (!url)    return; *url++    = '\0';

    pos += snprintf(
        view_buf + pos, sizeof(view_buf) - pos,
        "[#%s by %s] %s\r\nFile: %s\r\n----------------------------------------\r\n%s\r\n----------------------------------------\r\nReplies:\r\n",
        id, author, title, url[0] ? url : "None", raw
    );

    for (int r = 0; r < n->reply_count && pos + 128 < sizeof(view_buf); ++r) {
        char rcopy[SM_STR_LEN];
        char* rid;
        char* rauthor;
        char* rtext;
        snprintf(rcopy, sizeof(rcopy), "%s", n->replies[r]);
        rid     = rcopy;
        rauthor = strchr(rid, '|');     if (!rauthor) continue; *rauthor++ = '\0';
        rtext   = strchr(rauthor, '|'); if (!rtext)   continue; *rtext++   = '\0';
        if (strcmp(rid, id) == 0) {
            pos += snprintf(view_buf + pos, sizeof(view_buf) - pos, "  <%s> %s\r\n", rauthor, rtext);
        }
    }

    SetWindowTextA(hView, view_buf);
}

void AppUI_RenderSelectedTrade(AppWindow* app, int idx) {
    if (!app || !app->node) {
        return;
    }
    if (TryEnterCriticalSection(&g_node_cs)) {
        render_trade_internal(app, idx);
        LeaveCriticalSection(&g_node_cs);
    }
}

void AppUI_Refresh(AppWindow* app) {
    StarMapNode* n;
    HWND hIm;
    char im_buf[8192] = { 0 };
    char my_alias[64] = { 0 };
    size_t pos = 0;

    if (!app || !app->node) {
        return;
    }

    n = app->node;
    hIm = GetDlgItem(app->hwnd, IDC_EDIT_IM_FEED);

    EnterCriticalSection(&g_node_cs);

    snprintf(my_alias, sizeof(my_alias), "%s", n->alias);
    trim_ws(my_alias);

    if (g_selected_user[0] == '\0' && n->other_user_count > 0) {
        char im_lbl[128];
        snprintf(g_selected_user, sizeof(g_selected_user), "%s", n->other_users[0]);
        trim_ws(g_selected_user);
        snprintf(im_lbl, sizeof(im_lbl), "Private IMs (Target: %s):", g_selected_user);
        SetDlgItemTextA(app->hwnd, IDC_IM_LABEL, im_lbl);
    }

    for (int i = 0; i < n->whisper_count && pos + 128 < sizeof(im_buf); ++i) {
        char copy[SM_STR_LEN];
        char* p1;
        char* p2;
        snprintf(copy, sizeof(copy), "%s", n->whispers[i]);
        p1 = strchr(copy, '|');
        p2 = p1 ? strchr(p1 + 1, '|') : NULL;
        if (p1 && p2) {
            char* sender = copy;
            char* recip  = p1 + 1;
            char* body   = p2 + 1;
            *p1 = '\0';
            *p2 = '\0';
            trim_ws(sender);
            trim_ws(recip);
            if (n->is_logged_in &&
                (_stricmp(sender, my_alias) == 0 || _stricmp(recip, my_alias) == 0)) {
                pos += snprintf(
                    im_buf + pos, sizeof(im_buf) - pos,
                    "[%s -> %s]: %s\r\n", sender, recip, body
                );
            }
        }
    }
    SetWindowTextA(hIm, im_buf[0] ? im_buf : "Click a pilot star in 3D orbit to select IM target.");
    SendMessageA(hIm, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
    SendMessageA(hIm, EM_SCROLLCARET, 0, 0);

    if (!is_trade_room(app)) {
        HWND hChat = GetDlgItem(app->hwnd, IDC_EDIT_CHAT_FEED);
        char chat_buf[16384] = { 0 };
        size_t cpos = 0;
        for (int i = 0; i < n->chat_count && cpos + 128 < sizeof(chat_buf); ++i) {
            char copy[SM_STR_LEN];
            char* p1;
            char* p2;
            snprintf(copy, sizeof(copy), "%s", n->chats[i]);
            p1 = strchr(copy, '|');
            p2 = p1 ? strchr(p1 + 1, '|') : NULL;
            if (p1 && p2) {
                *p1 = '\0';
                *p2 = '\0';
                if (strcmp(copy, n->current_room) == 0) {
                    cpos += snprintf(
                        chat_buf + cpos, sizeof(chat_buf) - cpos,
                        "<%s> %s\r\n", p1 + 1, p2 + 1
                    );
                }
            }
        }
        SetWindowTextA(
            hChat,
            chat_buf[0] ? chat_buf : "Orbit and click any 3D Lobby planet to warp in, or chat below."
        );
        SendMessageA(hChat, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
        SendMessageA(hChat, EM_SCROLLCARET, 0, 0);
    } else {
        HWND hTrades = GetDlgItem(app->hwnd, IDC_LIST_TRADES);
        int sel_t = (int)SendMessageA(hTrades, LB_GETCURSEL, 0, 0);
        SendMessageA(hTrades, LB_RESETCONTENT, 0, 0);

        for (int i = 0; i < n->trade_count; ++i) {
            char copy[SM_STR_LEN];
            char disp[512];
            char* id;
            char* author;
            char* title;
            char* raw;
            char* url;
            snprintf(copy, sizeof(copy), "%s", n->trades[i]);
            id     = copy;
            author = strchr(id, '|');     if (!author) continue; *author++ = '\0';
            title  = strchr(author, '|'); if (!title)  continue; *title++  = '\0';
            raw    = strchr(title, '|');  if (!raw)    continue; *raw++    = '\0';
            url    = strchr(raw, '|');    if (!url)    continue; *url++    = '\0';

            snprintf(
                disp, sizeof(disp), "[#%s] %s (by %s)%s",
                id, title, author, url[0] ? " [ZIP]" : ""
            );
            SendMessageA(hTrades, LB_ADDSTRING, 0, (LPARAM)disp);
        }
        if (sel_t < 0 && n->trade_count > 0) {
            sel_t = n->trade_count - 1;
        }
        if (sel_t >= 0 && sel_t < n->trade_count) {
            SendMessageA(hTrades, LB_SETCURSEL, sel_t, 0);
        }
        render_trade_internal(app, sel_t);
    }

    rebuild_3d_scene_locked(app);
    LeaveCriticalSection(&g_node_cs);

    if (g_map3d != NULL) {
        InvalidateRect(app->hwnd, &g_map3d->viewport, FALSE);
    }
}
void AppUI_SwitchRoomMode(AppWindow* app) {
    int trade;
    char label[128];

    if (!app || !app->node) {
        return;
    }

    trade = is_trade_room(app);
    snprintf(label, sizeof(label), "%s:", app->node->current_room);
    SetDlgItemTextA(app->hwnd, IDC_FEED_LABEL, label);

    /* Keep Footer Status & Save/Delete Always Visible */
    ShowWindow(GetDlgItem(app->hwnd, IDC_EDIT_LOG_CODE),    SW_SHOW);
    ShowWindow(GetDlgItem(app->hwnd, IDC_BTN_SAVE_PUBLIC),  SW_SHOW);
    ShowWindow(GetDlgItem(app->hwnd, IDC_BTN_DELETE_FILES), SW_SHOW);

    /* Toggle Chat Room Controls */
    ShowWindow(GetDlgItem(app->hwnd, IDC_EDIT_CHAT_FEED),   trade ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(app->hwnd, IDC_EDIT_CHAT_MSG),    trade ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(app->hwnd, IDC_BTN_SEND_CHAT),    trade ? SW_HIDE : SW_SHOW);

    /* Toggle Trade Room Controls & Labels */
    ShowWindow(GetDlgItem(app->hwnd, IDC_LIST_TRADES),      trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, IDC_EDIT_TRADE_VIEW),  trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, 9001),                 trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, IDC_EDIT_TRADE_TITLE), trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, 9002),                 trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, IDC_EDIT_TRADE_RAW),   trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, 9003),                 trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, IDC_EDIT_ATTACH_URL),  trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, IDC_BTN_POST_TRADE),   trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, IDC_BTN_REPLY_TRADE),  trade ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(app->hwnd, IDC_BTN_DL_TRADE),     trade ? SW_SHOW : SW_HIDE);

    AppUI_Refresh(app);
}
