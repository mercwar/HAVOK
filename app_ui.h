#ifndef APP_UI_H
#define APP_UI_H

#include <windows.h>
#include <stddef.h>
#include "starmap_node.h"
#include "starmap_3d.h"

#ifndef WM_APP_NET_DONE
#define WM_APP_NET_DONE (WM_APP + 1)
#endif

#ifndef IDC_BANNER
enum {
    IDC_BANNER = 100,
    IDC_ALIAS, IDC_BTN_LOGIN, IDC_BTN_SYNC, IDC_BTN_SPAWN, IDC_BTN_OPEN_DL, IDC_BTN_RESET_CAM,
    IDC_EDIT_MAP_SEARCH, IDC_BTN_CLEAR_SEARCH,
    IDC_BTN_FILT_ALL, IDC_BTN_FILT_LOBBIES, IDC_BTN_FILT_USERS, IDC_BTN_FILT_FILES,
    IDC_BTN_DIM_DOWN, IDC_BTN_DIM_UP,
    IDC_FEED_LABEL, IDC_EDIT_CHAT_FEED,
    IDC_EDIT_LOG_CODE, IDC_BTN_SAVE_PUBLIC, IDC_BTN_DELETE_FILES,
    IDC_LIST_TRADES, IDC_EDIT_TRADE_VIEW,
    IDC_EDIT_CHAT_MSG, IDC_BTN_SEND_CHAT,
    IDC_EDIT_TRADE_TITLE, IDC_EDIT_TRADE_RAW, IDC_EDIT_ATTACH_URL,
    IDC_BTN_UPLOAD_ZIP, IDC_BTN_POST_TRADE, IDC_BTN_REPLY_TRADE, IDC_BTN_DL_TRADE,
    IDC_IM_LABEL, IDC_EDIT_IM_FEED, IDC_EDIT_IM_MSG, IDC_BTN_SEND_IM,
    IDT_AUTO_SYNC = 901
};
#endif

#ifndef TASK_SYNC
enum {
    TASK_SYNC = 1,
    TASK_LOGIN,
    TASK_SEND_CHAT,
    TASK_SEND_IM,
    TASK_UPLOAD_FILE,
    TASK_POST_TRADE,
    TASK_REPLY_TRADE,
    TASK_DL_TRADE,
    TASK_LOGOUT_KEEP,
    TASK_LOGOUT_DELETE
};
#endif

typedef struct AppWindow AppWindow;

struct AppWindow {
    HWND hwnd;
    StarMapNode* node;
    int (*Run)(AppWindow* self, int nCmdShow);
    void (*Destroy)(AppWindow* self);
};

typedef struct WorkerResult {
    int task_type;
    int ok;
    char status[256];
    char extra_url[256];
} WorkerResult;

extern CRITICAL_SECTION g_node_cs;

AppWindow* AppWindow_Create(HINSTANCE hInst);

void AppUI_Init(void);
void AppUI_Free(void);
void AppUI_GetDownloadsDir(char* dir_out, size_t dir_sz);
void AppUI_SpawnNewInstance(void);

int AppUI_QueueTask(AppWindow* app, int type, int trade_idx,
                    const char* s1, const char* s2, const char* s3, int silent);

void AppUI_PaintStarMap(AppWindow* app, HDC hdc);
void AppUI_OnMouseDown(AppWindow* app, int button, int mx, int my);
void AppUI_OnMouseMove(AppWindow* app, int mx, int my);
void AppUI_OnMouseUp(AppWindow* app, int button, int mx, int my);
void AppUI_OnMouseWheel(AppWindow* app, int delta);
void AppUI_ResetCamera(AppWindow* app);
void AppUI_AdjustDimmer(AppWindow* app, float delta);
void AppUI_SetFilter(AppWindow* app, int filter_mode);
void AppUI_SetSearch(AppWindow* app, const char* query);

void AppUI_RenderSelectedTrade(AppWindow* app, int idx);
void AppUI_Refresh(AppWindow* app);
void AppUI_SwitchRoomMode(AppWindow* app);

int AppUI_HasDuplicateName(const char* candidate, const char* const* items, int count);
int AppUI_HasDuplicateItem(const char* candidate, const char (*items)[SM_STR_LEN], int count);
int AppUI_PromptLogoutReminder(AppWindow* app, int wipe_username);

#endif