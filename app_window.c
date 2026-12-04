#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "resource.h"
#include "app_ui.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")

/* HAVOK Tactical Dark Win64 Palette */
#define HAVOK_COL_BG          RGB(11, 15, 25)
#define HAVOK_COL_PANEL       RGB(19, 26, 42)
#define HAVOK_COL_TEXT        RGB(228, 240, 255)
#define HAVOK_COL_LABEL       RGB(130, 185, 240)
#define HAVOK_COL_BANNER      RGB(95, 215, 255)

#define HAVOK_BTN_FILL        RGB(24, 34, 54)
#define HAVOK_BTN_FILL_DOWN   RGB(15, 21, 35)
#define HAVOK_BTN_FILL_FOCUS  RGB(32, 46, 74)
#define HAVOK_BTN_EDGE_STD    RGB(58, 88, 134)
#define HAVOK_BTN_EDGE_CYAN   RGB(55, 195, 255)
#define HAVOK_BTN_EDGE_GOLD   RGB(245, 185, 55)
#define HAVOK_BTN_EDGE_RED    RGB(225, 75, 85)

#define HAVOK_LOGOUT_REMINDER_BANNER \
    "Remember to export and wipe your username before you log out."

static HBRUSH g_brHavokBg    = NULL;
static HBRUSH g_brHavokPanel = NULL;
static HFONT  g_hfHavokUI    = NULL;
static HFONT  g_hfHavokBold  = NULL;
static WNDPROC g_prevEditProc  = NULL;
static char g_pendingLogoutCode[32] = { 0 };
static int  g_pendingCloseAfterLogout = 0;

typedef HRESULT (WINAPI *PFN_DwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
typedef HRESULT (WINAPI *PFN_SetWindowTheme)(HWND, LPCWSTR, LPCWSTR);

static void generate_logout_code(char* out, size_t out_sz) {
    unsigned long r = (unsigned long)(GetTickCount64() % 900000ULL) + 100000ULL;
    snprintf(out, out_sz, "PUB-%lu", r);
}

static void append_log_line(HWND hwnd, const char* line) {
    char cur[4096] = { 0 };
    char next[4352] = { 0 };
    if (!line || !line[0]) {
        return;
    }
    GetDlgItemTextA(hwnd, IDC_EDIT_LOG_CODE, cur, sizeof(cur));
    if (cur[0]) {
        snprintf(next, sizeof(next), "%s\r\n%s", cur, line);
    } else {
        snprintf(next, sizeof(next), "%s", line);
    }
    SetDlgItemTextA(hwnd, IDC_EDIT_LOG_CODE, next);
}

static int edit_contains_code(HWND hwnd, const char* code) {
    char buf[4096] = { 0 };
    if (!code || !code[0]) {
        return 0;
    }
    GetDlgItemTextA(hwnd, IDC_EDIT_LOG_CODE, buf, sizeof(buf));
    return (strstr(buf, code) != NULL);
}

static LRESULT CALLBACK EnterSubmitEditProc(HWND hEdit, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        HWND hParent = GetParent(hEdit);
        int id = GetDlgCtrlID(hEdit);
        int targetBtn = 0;

        if (id == IDC_ALIAS) {
            targetBtn = IDC_BTN_LOGIN;
        } else if (id == IDC_EDIT_CHAT_MSG) {
            targetBtn = IDC_BTN_SEND_CHAT;
        } else if (id == IDC_EDIT_IM_MSG) {
            targetBtn = IDC_BTN_SEND_IM;
        } else if (id == IDC_EDIT_TRADE_RAW || id == IDC_EDIT_TRADE_TITLE) {
            targetBtn = IDC_BTN_POST_TRADE;
        } else if (id == IDC_EDIT_LOG_CODE) {
            targetBtn = IDC_BTN_SAVE_PUBLIC;
        }

        if (targetBtn != 0 && hParent != NULL) {
            SendMessageA(hParent, WM_COMMAND, MAKEWPARAM(targetBtn, BN_CLICKED),
                         (LPARAM)GetDlgItem(hParent, targetBtn));
            return 0;
        }
    }
    if (msg == WM_CHAR && wp == '\r') {
        int id = GetDlgCtrlID(hEdit);
        if (id == IDC_ALIAS || id == IDC_EDIT_CHAT_MSG || id == IDC_EDIT_IM_MSG ||
            id == IDC_EDIT_TRADE_RAW || id == IDC_EDIT_TRADE_TITLE || id == IDC_EDIT_LOG_CODE) {
            return 0;
        }
    }
    return CallWindowProcA(g_prevEditProc, hEdit, msg, wp, lp);
}

static int is_duplicate_pilot_alias(AppWindow* app, const char* candidate) {
    int dup = 0;

    if (!app || !app->node || !candidate || candidate[0] == '\0') {
        return 0;
    }

    EnterCriticalSection(&g_node_cs);
    if (app->node->is_logged_in && _stricmp(app->node->alias, candidate) == 0) {
        dup = 1;
    }
    if (!dup) {
        int i;
        for (i = 0; i < app->node->other_user_count; ++i) {
            if (_stricmp(app->node->other_users[i], candidate) == 0) {
                dup = 1;
                break;
            }
        }
    }
    LeaveCriticalSection(&g_node_cs);

    return dup;
}

static void apply_win11_dark_chrome(HWND hwnd) {
    HMODULE hDwm = LoadLibraryA("dwmapi.dll");
    if (hDwm != NULL) {
        PFN_DwmSetWindowAttribute pfnDwm =
            (PFN_DwmSetWindowAttribute)GetProcAddress(hDwm, "DwmSetWindowAttribute");
        if (pfnDwm != NULL) {
            BOOL dark = TRUE;
            COLORREF captionBg   = RGB(15, 23, 38);    /* dark navy caption background */
            COLORREF captionText = RGB(245, 248, 255); /* bright white title bar text */
            COLORREF borderCol   = RGB(45, 70, 110);   /* subtle tactical blue border */

            pfnDwm(hwnd, 20, &dark, sizeof(dark));               /* DWMWA_USE_IMMERSIVE_DARK_MODE */
            pfnDwm(hwnd, 34, &borderCol, sizeof(borderCol));     /* DWMWA_BORDER_COLOR */
            pfnDwm(hwnd, 35, &captionBg, sizeof(captionBg));     /* DWMWA_CAPTION_COLOR */
            pfnDwm(hwnd, 36, &captionText, sizeof(captionText)); /* DWMWA_TEXT_COLOR */
        }
        FreeLibrary(hDwm);
    }
}

static BOOL CALLBACK style_child_proc(HWND hChild, LPARAM lp) {
    PFN_SetWindowTheme pfnTheme = (PFN_SetWindowTheme)lp;
    char cls[32] = { 0 };
    GetClassNameA(hChild, cls, sizeof(cls));

    if (_stricmp(cls, "Button") == 0) {
        LONG style = GetWindowLongA(hChild, GWL_STYLE);
        SetWindowLongA(hChild, GWL_STYLE, (style & ~BS_TYPEMASK) | BS_OWNERDRAW);
        SendMessageA(hChild, WM_SETFONT, (WPARAM)g_hfHavokBold, TRUE);
    } else {
        SendMessageA(hChild, WM_SETFONT, (WPARAM)g_hfHavokUI, TRUE);
        if (_stricmp(cls, "Edit") == 0 && g_prevEditProc == NULL) {
            g_prevEditProc = (WNDPROC)SetWindowLongPtrA(hChild, GWLP_WNDPROC, (LONG_PTR)EnterSubmitEditProc);
        } else if (_stricmp(cls, "Edit") == 0 && g_prevEditProc != NULL) {
            SetWindowLongPtrA(hChild, GWLP_WNDPROC, (LONG_PTR)EnterSubmitEditProc);
        }
        if (pfnTheme != NULL) {
            pfnTheme(hChild, L"DarkMode_Explorer", NULL);
        }
    }
    return TRUE;
}

static void apply_havok_child_theme(HWND hwnd) {
    HMODULE hUx = LoadLibraryA("uxtheme.dll");
    PFN_SetWindowTheme pfnTheme = NULL;
    if (hUx != NULL) {
        pfnTheme = (PFN_SetWindowTheme)GetProcAddress(hUx, "SetWindowTheme");
    }
    EnumChildWindows(hwnd, style_child_proc, (LPARAM)pfnTheme);
    SendDlgItemMessageA(hwnd, IDC_BANNER, WM_SETFONT, (WPARAM)g_hfHavokBold, TRUE);
    SendDlgItemMessageA(hwnd, IDC_FEED_LABEL, WM_SETFONT, (WPARAM)g_hfHavokBold, TRUE);
    SendDlgItemMessageA(hwnd, IDC_IM_LABEL, WM_SETFONT, (WPARAM)g_hfHavokBold, TRUE);
    if (hUx != NULL) {
        FreeLibrary(hUx);
    }
}

static void draw_havok_button(const DRAWITEMSTRUCT* dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int pressed = (dis->itemState & ODS_SELECTED) != 0;
    int focused = (dis->itemState & ODS_FOCUS) != 0;
    int disabled = (dis->itemState & ODS_DISABLED) != 0;
    int id = (int)dis->CtlID;
    char text[128] = { 0 };
    COLORREF fillCol = pressed ? HAVOK_BTN_FILL_DOWN : (focused ? HAVOK_BTN_FILL_FOCUS : HAVOK_BTN_FILL);
    COLORREF edgeCol = HAVOK_BTN_EDGE_STD;
    COLORREF textCol = disabled ? RGB(105, 118, 140) : HAVOK_COL_TEXT;
    HBRUSH hFill;
    HPEN hPen;
    HBRUSH oldBrush;
    HPEN oldPen;

    if (id == IDC_BTN_LOGIN || id == IDC_BTN_SEND_CHAT || id == IDC_BTN_SEND_IM ||
        id == IDC_BTN_POST_TRADE || id == IDC_BTN_SAVE_PUBLIC) {
        edgeCol = HAVOK_BTN_EDGE_CYAN;
        if (!pressed) {
            fillCol = RGB(22, 42, 66);
        }
        textCol = RGB(195, 240, 255);
    } else if (id == IDC_BTN_UPLOAD_ZIP || id == IDC_BTN_DL_TRADE) {
        edgeCol = HAVOK_BTN_EDGE_GOLD;
        if (!pressed) {
            fillCol = RGB(44, 38, 24);
        }
        textCol = RGB(255, 232, 165);
    } else if (id == IDC_BTN_DELETE_FILES) {
        edgeCol = HAVOK_BTN_EDGE_RED;
        if (!pressed) {
            fillCol = RGB(52, 22, 28);
        }
        textCol = RGB(255, 185, 190);
    }

    hFill = CreateSolidBrush(fillCol);
    hPen = CreatePen(PS_SOLID, 1, edgeCol);
    oldBrush = (HBRUSH)SelectObject(hdc, hFill);
    oldPen = (HPEN)SelectObject(hdc, hPen);

    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);

    if (!pressed) {
        HPEN hTop = CreatePen(PS_SOLID, 1, RGB(65, 95, 140));
        SelectObject(hdc, hTop);
        MoveToEx(hdc, rc.left + 1, rc.top + 1, NULL);
        LineTo(hdc, rc.right - 1, rc.top + 1);
        SelectObject(hdc, hPen);
        DeleteObject(hTop);
    }

    GetWindowTextA(dis->hwndItem, text, sizeof(text));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textCol);
    SelectObject(hdc, g_hfHavokBold ? g_hfHavokBold : GetStockObject(DEFAULT_GUI_FONT));

    if (pressed) {
        OffsetRect(&rc, 1, 1);
    }
    DrawTextA(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(hFill);
    DeleteObject(hPen);
}

static void prepare_logout_code_prompt(HWND hwnd, AppWindow* app) {
    char prompt[256];
    generate_logout_code(g_pendingLogoutCode, sizeof(g_pendingLogoutCode));
    snprintf(
        prompt, sizeof(prompt),
        "LOGOFF CODE: %s | Type this code here & click 'Save to public' to leave files on server, or click 'Delete' to remove files.",
        g_pendingLogoutCode
    );
    SetDlgItemTextA(hwnd, IDC_EDIT_LOG_CODE, g_pendingLogoutCode);
    SetDlgItemTextA(hwnd, IDC_BANNER, prompt);
    (void)app;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    AppWindow* app = (AppWindow*)GetWindowLongPtrA(hwnd, GWLP_USERDATA);

    if (msg == WM_NCCREATE) {
        CREATESTRUCTA* cs = (CREATESTRUCTA*)lp;
        app = (AppWindow*)cs->lpCreateParams;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)app);
        app->hwnd = hwnd;
        return TRUE;
    }
    if (app == NULL) {
        return DefWindowProcA(hwnd, msg, wp, lp);
    }

    if (msg == WM_CREATE) {
        HICON hIcon;
        g_brHavokBg    = CreateSolidBrush(HAVOK_COL_BG);
        g_brHavokPanel = CreateSolidBrush(HAVOK_COL_PANEL);
        g_hfHavokUI    = CreateFontA(
            17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI"
        );
        g_hfHavokBold  = CreateFontA(
            17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI"
        );

        apply_win11_dark_chrome(hwnd);

        hIcon = LoadIconA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(IDI_APP_ICON));
        if (hIcon != NULL) {
            SendMessageA(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
            SendMessageA(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
        }

        /* Top Banner (y=8, h=20) */
        CreateWindowA(
            "STATIC",
            "[HAVOK] OFFLINE - Enter Pilot Name and click Log In. Drag 3D StarMap to orbit, pan, and zoom.",
            WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
            16, 8, 1232, 20, hwnd, (HMENU)IDC_BANNER, NULL, NULL
        );

        /* Top Bar Row 1 (y=32, h=24): Pilot Login + Dim on Left, Action Buttons Right-Aligned to x=1248 */
        CreateWindowA("STATIC", "Pilot Name:", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
            16, 32, 74, 24, hwnd, NULL, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            94, 32, 132, 24, hwnd, (HMENU)IDC_ALIAS, NULL, NULL);
        CreateWindowA("BUTTON", "Log In", WS_CHILD | WS_VISIBLE,
            232, 32, 76, 24, hwnd, (HMENU)IDC_BTN_LOGIN, NULL, NULL);

        CreateWindowA("STATIC", "Dim:", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
            324, 32, 32, 24, hwnd, NULL, NULL, NULL);
        CreateWindowA("BUTTON", "-", WS_CHILD | WS_VISIBLE,
            360, 32, 24, 24, hwnd, (HMENU)IDC_BTN_DIM_DOWN, NULL, NULL);
        CreateWindowA("BUTTON", "+", WS_CHILD | WS_VISIBLE,
            388, 32, 24, 24, hwnd, (HMENU)IDC_BTN_DIM_UP, NULL, NULL);

        CreateWindowA("BUTTON", "Sync Map", WS_CHILD | WS_VISIBLE,
            686, 32, 88, 24, hwnd, (HMENU)IDC_BTN_SYNC, NULL, NULL);
        CreateWindowA("BUTTON", "Reset 3D Cam", WS_CHILD | WS_VISIBLE,
            780, 32, 108, 24, hwnd, (HMENU)IDC_BTN_RESET_CAM, NULL, NULL);
        CreateWindowA("BUTTON", "New Window", WS_CHILD | WS_VISIBLE,
            894, 32, 102, 24, hwnd, (HMENU)IDC_BTN_SPAWN, NULL, NULL);
        CreateWindowA("BUTTON", "Upload File Star", WS_CHILD | WS_VISIBLE,
            1002, 32, 118, 24, hwnd, (HMENU)IDC_BTN_UPLOAD_ZIP, NULL, NULL);
        CreateWindowA("BUTTON", "Open Downloads", WS_CHILD | WS_VISIBLE,
            1126, 32, 122, 24, hwnd, (HMENU)IDC_BTN_OPEN_DL, NULL, NULL);

        /* Column 1 Row 2 (x=16..590, y=64, h=24): Search Input + Search Button + Filter Buttons */
        CreateWindowA("STATIC", "Search:", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
            16, 64, 74, 24, hwnd, NULL, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            94, 64, 132, 24, hwnd, (HMENU)IDC_EDIT_MAP_SEARCH, NULL, NULL);
        CreateWindowA("BUTTON", "Search", WS_CHILD | WS_VISIBLE,
            232, 64, 76, 24, hwnd, (HMENU)IDC_BTN_CLEAR_SEARCH, NULL, NULL);

        CreateWindowA("BUTTON", "All", WS_CHILD | WS_VISIBLE,
            324, 64, 46, 24, hwnd, (HMENU)IDC_BTN_FILT_ALL, NULL, NULL);
        CreateWindowA("BUTTON", "Lobbies", WS_CHILD | WS_VISIBLE,
            374, 64, 72, 24, hwnd, (HMENU)IDC_BTN_FILT_LOBBIES, NULL, NULL);
        CreateWindowA("BUTTON", "Users", WS_CHILD | WS_VISIBLE,
            450, 64, 68, 24, hwnd, (HMENU)IDC_BTN_FILT_USERS, NULL, NULL);
        CreateWindowA("BUTTON", "Files", WS_CHILD | WS_VISIBLE,
            522, 64, 68, 24, hwnd, (HMENU)IDC_BTN_FILT_FILES, NULL, NULL);

        /* Column 2 (x=602..920, w=318, y=64..778): Lobby / Trade Feeds */
        CreateWindowA("STATIC", "Lobby: General:", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
            602, 64, 318, 24, hwnd, (HMENU)IDC_FEED_LABEL, NULL, NULL);

        /* Chat Room Controls */
        CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | WS_VSCROLL | ES_READONLY,
            602, 92, 318, 656, hwnd, (HMENU)IDC_EDIT_CHAT_FEED, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            602, 754, 234, 24, hwnd, (HMENU)IDC_EDIT_CHAT_MSG, NULL, NULL);
        CreateWindowA("BUTTON", "Send Chat", WS_CHILD | WS_VISIBLE,
            842, 754, 78, 24, hwnd, (HMENU)IDC_BTN_SEND_CHAT, NULL, NULL);

        /* Trade Room Controls (aligned full width x=602..920, w=318) */
        CreateWindowA("LISTBOX", "", WS_CHILD | WS_BORDER | WS_VSCROLL | LBS_NOTIFY,
            602, 92, 318, 190, hwnd, (HMENU)IDC_LIST_TRADES, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_BORDER | ES_MULTILINE | WS_VSCROLL | ES_READONLY,
            602, 288, 318, 370, hwnd, (HMENU)IDC_EDIT_TRADE_VIEW, NULL, NULL);

        /* Row 1 (y=664): Stacked Title Label + Input */
        CreateWindowA("STATIC", "Title:", WS_CHILD | SS_CENTERIMAGE,
            602, 664, 64, 24, hwnd, (HMENU)9001, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_BORDER | ES_AUTOHSCROLL,
            670, 664, 250, 24, hwnd, (HMENU)IDC_EDIT_TRADE_TITLE, NULL, NULL);

        /* Row 2 (y=694): Stacked Message Label + Input */
        CreateWindowA("STATIC", "Message:", WS_CHILD | SS_CENTERIMAGE,
            602, 694, 64, 24, hwnd, (HMENU)9002, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_BORDER | ES_AUTOHSCROLL,
            670, 694, 250, 24, hwnd, (HMENU)IDC_EDIT_TRADE_RAW, NULL, NULL);

        /* Row 3 (y=724): Stacked File URL Label + Read-Only Box */
        CreateWindowA("STATIC", "File URL:", WS_CHILD | SS_CENTERIMAGE,
            602, 724, 64, 24, hwnd, (HMENU)9003, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_BORDER | ES_AUTOHSCROLL | ES_READONLY,
            670, 724, 250, 24, hwnd, (HMENU)IDC_EDIT_ATTACH_URL, NULL, NULL);

        /* Row 4 (y=754): Evenly Spaced Action Buttons Flush to x=920, y=778 */
        CreateWindowA("BUTTON", "Post Trade", WS_CHILD,
            602, 754, 108, 24, hwnd, (HMENU)IDC_BTN_POST_TRADE, NULL, NULL);
        CreateWindowA("BUTTON", "Reply", WS_CHILD,
            716, 754, 82, 24, hwnd, (HMENU)IDC_BTN_REPLY_TRADE, NULL, NULL);
        CreateWindowA("BUTTON", "Download ZIP", WS_CHILD,
            804, 754, 116, 24, hwnd, (HMENU)IDC_BTN_DL_TRADE, NULL, NULL);

        /* Column 3 (x=932..1248, w=316, y=64..778): Private IM Section */
        CreateWindowA("STATIC", "Private IMs (Click a Pilot Star in 3D Orbit):", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
            932, 64, 316, 24, hwnd, (HMENU)IDC_IM_LABEL, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | WS_VSCROLL | ES_READONLY,
            932, 92, 316, 656, hwnd, (HMENU)IDC_EDIT_IM_FEED, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
            932, 754, 236, 24, hwnd, (HMENU)IDC_EDIT_IM_MSG, NULL, NULL);
        CreateWindowA("BUTTON", "Send IM", WS_CHILD | WS_VISIBLE,
            1174, 754, 74, 24, hwnd, (HMENU)IDC_BTN_SEND_IM, NULL, NULL);

        /* Footer Row (y=788..840): Full-Width Status/Log Box + Stacked Save / Delete Buttons */
        CreateWindowA("EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | WS_VSCROLL | ES_AUTOVSCROLL,
            16, 788, 1100, 52, hwnd, (HMENU)IDC_EDIT_LOG_CODE, NULL, NULL);
        CreateWindowA("BUTTON", "Save to public", WS_CHILD | WS_VISIBLE,
            1124, 788, 124, 24, hwnd, (HMENU)IDC_BTN_SAVE_PUBLIC, NULL, NULL);
        CreateWindowA("BUTTON", "Delete", WS_CHILD | WS_VISIBLE,
            1124, 816, 124, 24, hwnd, (HMENU)IDC_BTN_DELETE_FILES, NULL, NULL);




        apply_havok_child_theme(hwnd);
        AppUI_QueueTask(app, TASK_SYNC, -1, NULL, NULL, NULL, 1);
        SetTimer(hwnd, IDT_AUTO_SYNC, 5000, NULL);
    } else if (msg == WM_DRAWITEM) {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lp;
        if (dis != NULL && dis->CtlType == ODT_BUTTON) {
            draw_havok_button(dis);
            return TRUE;
        }
    } else if (msg == WM_CTLCOLORSTATIC) {
        HDC hdcCtrl = (HDC)wp;
        HWND hCtrl = (HWND)lp;
        int ctrlId = GetDlgCtrlID(hCtrl);
        SetTextColor(hdcCtrl, (ctrlId == IDC_BANNER) ? HAVOK_COL_BANNER : HAVOK_COL_LABEL);
        SetBkColor(hdcCtrl, HAVOK_COL_BG);
        return (LRESULT)g_brHavokBg;
    } else if (msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX) {
        HDC hdcCtrl = (HDC)wp;
        SetTextColor(hdcCtrl, HAVOK_COL_TEXT);
        SetBkColor(hdcCtrl, HAVOK_COL_PANEL);
        return (LRESULT)g_brHavokPanel;
    } else if (msg == WM_ERASEBKGND) {
        HDC hdc = (HDC)wp;
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, g_brHavokBg ? g_brHavokBg : (HBRUSH)GetStockObject(BLACK_BRUSH));
        return 1;
    } else if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        AppUI_PaintStarMap(app, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    } else if (msg == WM_LBUTTONDOWN) {
        AppUI_OnMouseDown(app, 1, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
    } else if (msg == WM_RBUTTONDOWN) {
        AppUI_OnMouseDown(app, 2, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
    } else if (msg == WM_MOUSEMOVE) {
        AppUI_OnMouseMove(app, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
    } else if (msg == WM_LBUTTONUP) {
        AppUI_OnMouseUp(app, 1, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
    } else if (msg == WM_RBUTTONUP) {
        AppUI_OnMouseUp(app, 2, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
    } else if (msg == WM_MOUSEWHEEL) {
        AppUI_OnMouseWheel(app, GET_WHEEL_DELTA_WPARAM(wp));
    } else if (msg == WM_TIMER && wp == IDT_AUTO_SYNC) {
        AppUI_QueueTask(app, TASK_SYNC, -1, NULL, NULL, NULL, 1);
    } else if (msg == WM_APP_NET_DONE) {
        WorkerResult* res = (WorkerResult*)lp;
        if (res != NULL) {
            if (res->ok) {
                if (res->task_type == TASK_LOGIN) {
                    char title[128];
                    EnterCriticalSection(&g_node_cs);
                    snprintf(title, sizeof(title), "[HAVOK] 3D Tactical StarMap - %s", app->node->alias);
                    LeaveCriticalSection(&g_node_cs);
                    SetWindowTextA(hwnd, title);
                } else if (res->task_type == TASK_SEND_CHAT) {
                    SetDlgItemTextA(hwnd, IDC_EDIT_CHAT_MSG, "");
                } else if (res->task_type == TASK_SEND_IM) {
                    SetDlgItemTextA(hwnd, IDC_EDIT_IM_MSG, "");
                } else if (res->task_type == TASK_UPLOAD_FILE) {
                    SetDlgItemTextA(hwnd, IDC_EDIT_ATTACH_URL, res->extra_url);
                } else if (res->task_type == TASK_POST_TRADE) {
                    SetDlgItemTextA(hwnd, IDC_EDIT_TRADE_TITLE, "");
                    SetDlgItemTextA(hwnd, IDC_EDIT_TRADE_RAW, "");
                    SetDlgItemTextA(hwnd, IDC_EDIT_ATTACH_URL, "");
                } else if (res->task_type == TASK_REPLY_TRADE) {
                    SetDlgItemTextA(hwnd, IDC_EDIT_TRADE_RAW, "");
                }
                AppUI_Refresh(app);
            }
            if (res->status[0]) {
                SetDlgItemTextA(hwnd, IDC_BANNER, res->status);
                append_log_line(hwnd, res->status);
            }
            free(res);
        }
        if (g_pendingCloseAfterLogout) {
            g_pendingCloseAfterLogout = 0;
            DestroyWindow(hwnd);
        }
    } else if (msg == WM_COMMAND) {
        int id = LOWORD(wp);
        int code = HIWORD(wp);

        if (id == IDC_EDIT_MAP_SEARCH && code == EN_CHANGE) {
            char q[64] = { 0 };
            GetDlgItemTextA(hwnd, IDC_EDIT_MAP_SEARCH, q, sizeof(q));
            AppUI_SetSearch(app, q);
        } else if (id == IDC_BTN_CLEAR_SEARCH) {
            SetDlgItemTextA(hwnd, IDC_EDIT_MAP_SEARCH, "");
            AppUI_SetSearch(app, "");
        } else if (id == IDC_BTN_FILT_ALL) {
            AppUI_SetFilter(app, SM3D_FILTER_ALL);
        } else if (id == IDC_BTN_FILT_LOBBIES) {
            AppUI_SetFilter(app, SM3D_FILTER_LOBBIES);
        } else if (id == IDC_BTN_FILT_USERS) {
            AppUI_SetFilter(app, SM3D_FILTER_USERS);
        } else if (id == IDC_BTN_FILT_FILES) {
            AppUI_SetFilter(app, SM3D_FILTER_FILES);
        } else if (id == IDC_BTN_DIM_DOWN) {
            AppUI_AdjustDimmer(app, -0.15f);
        } else if (id == IDC_BTN_DIM_UP) {
            AppUI_AdjustDimmer(app, +0.15f);
        } else if (id == IDC_LIST_TRADES && code == LBN_SELCHANGE) {
            int sel = (int)SendDlgItemMessageA(hwnd, IDC_LIST_TRADES, LB_GETCURSEL, 0, 0);
            AppUI_RenderSelectedTrade(app, sel);
        } else if (id == IDC_BTN_LOGIN) {
            char alias[64] = { 0 };
            GetDlgItemTextA(hwnd, IDC_ALIAS, alias, sizeof(alias));
            if (is_duplicate_pilot_alias(app, alias)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Duplicate username rejected.");
                append_log_line(hwnd, "[HAVOK] Duplicate username rejected.");
            } else if (AppUI_QueueTask(app, TASK_LOGIN, -1, alias, NULL, NULL, 0)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Warping pilot into StarMap...");
                append_log_line(hwnd, "[HAVOK] Warping pilot into StarMap...");
            }
        } else if (id == IDC_BTN_SYNC) {
            if (AppUI_QueueTask(app, TASK_SYNC, -1, NULL, NULL, NULL, 0)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Scanning 3D sector...");
            }
        } else if (id == IDC_BTN_RESET_CAM) {
            AppUI_ResetCamera(app);
        } else if (id == IDC_BTN_SPAWN) {
            AppUI_SpawnNewInstance();
        } else if (id == IDC_BTN_OPEN_DL) {
            char dir[MAX_PATH];
            AppUI_GetDownloadsDir(dir, sizeof(dir));
            ShellExecuteA(hwnd, "open", dir, NULL, NULL, SW_SHOWNORMAL);
        } else if (id == IDC_BTN_SEND_CHAT) {
            char msg_txt[256] = { 0 };
            GetDlgItemTextA(hwnd, IDC_EDIT_CHAT_MSG, msg_txt, sizeof(msg_txt));
            if (AppUI_QueueTask(app, TASK_SEND_CHAT, -1, msg_txt, NULL, NULL, 0)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Transmitting comms...");
                append_log_line(hwnd, "[HAVOK] Transmitting comms...");
            }
        } else if (id == IDC_BTN_SEND_IM) {
            char target[64] = { 0 };
            char im_txt[256] = { 0 };
            char lbl[128] = { 0 };
            char* colon;

            GetDlgItemTextA(hwnd, IDC_IM_LABEL, lbl, sizeof(lbl));
            colon = strstr(lbl, "Target: ");
            if (colon) {
                char* endp;
                snprintf(target, sizeof(target), "%s", colon + 8);
                endp = strchr(target, ')');
                if (endp) {
                    *endp = '\0';
                }
            }

            GetDlgItemTextA(hwnd, IDC_EDIT_IM_MSG, im_txt, sizeof(im_txt));
            if (AppUI_QueueTask(app, TASK_SEND_IM, -1, target, im_txt, NULL, 0)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Sending private IM...");
                append_log_line(hwnd, "[HAVOK] Sending private IM...");
            }
        } else if (id == IDC_BTN_UPLOAD_ZIP) {
            OPENFILENAMEA ofn;
            char file_path[MAX_PATH] = { 0 };

            memset(&ofn, 0, sizeof(ofn));
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd;
            ofn.lpstrFilter = "All Files (*.*)\0*.*\0ZIP Archives (*.zip)\0*.zip\0";
            ofn.lpstrFile = file_path;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameA(&ofn)) {
                if (AppUI_QueueTask(app, TASK_UPLOAD_FILE, -1, file_path, NULL, NULL, 0)) {
                    SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Uploading file star to orbit...");
                    append_log_line(hwnd, "[HAVOK] Uploading file star to orbit...");
                }
            }
        } else if (id == IDC_BTN_POST_TRADE) {
            char title[96] = { 0 };
            char raw[180] = { 0 };
            char url[128] = { 0 };

            GetDlgItemTextA(hwnd, IDC_EDIT_TRADE_TITLE, title, sizeof(title));
            GetDlgItemTextA(hwnd, IDC_EDIT_TRADE_RAW, raw, sizeof(raw));
            GetDlgItemTextA(hwnd, IDC_EDIT_ATTACH_URL, url, sizeof(url));
            if (AppUI_QueueTask(app, TASK_POST_TRADE, -1, title, raw, url, 0)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Broadcasting RSS trade...");
                append_log_line(hwnd, "[HAVOK] Broadcasting RSS trade...");
            }
        } else if (id == IDC_BTN_REPLY_TRADE) {
            char reply_txt[200] = { 0 };
            int sel = (int)SendDlgItemMessageA(hwnd, IDC_LIST_TRADES, LB_GETCURSEL, 0, 0);

            GetDlgItemTextA(hwnd, IDC_EDIT_TRADE_RAW, reply_txt, sizeof(reply_txt));
            if (AppUI_QueueTask(app, TASK_REPLY_TRADE, sel, reply_txt, NULL, NULL, 0)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Posting reply...");
                append_log_line(hwnd, "[HAVOK] Posting reply...");
            }
        } else if (id == IDC_BTN_DL_TRADE || (id == IDC_LIST_TRADES && code == LBN_DBLCLK)) {
            char dir[MAX_PATH];
            int sel = (int)SendDlgItemMessageA(hwnd, IDC_LIST_TRADES, LB_GETCURSEL, 0, 0);

            AppUI_GetDownloadsDir(dir, sizeof(dir));
            if (AppUI_QueueTask(app, TASK_DL_TRADE, sel, dir, NULL, NULL, 0)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Downloading trade & ZIP...");
                append_log_line(hwnd, "[HAVOK] Downloading trade & ZIP...");
            }
        } else if (id == IDC_BTN_SAVE_PUBLIC) {
            if (g_pendingLogoutCode[0] == '\0') {
                prepare_logout_code_prompt(hwnd, app);
            } else if (!edit_contains_code(hwnd, g_pendingLogoutCode)) {
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Enter the exact logoff code in the box before clicking Save to public.");
                append_log_line(hwnd, "[HAVOK] Code mismatch: type the shown code and click Save to public.");
            } else {
                SetDlgItemTextA(hwnd, IDC_ALIAS, "");
                SetDlgItemTextA(hwnd, IDC_BANNER, HAVOK_LOGOUT_REMINDER_BANNER);
                g_pendingLogoutCode[0] = '\0';
                if (AppUI_QueueTask(app, TASK_LOGOUT_KEEP, -1, NULL, NULL, NULL, 0)) {
                    append_log_line(hwnd, "[HAVOK] Code verified. Saving files to public & logging off...");
                }
            }
        } else if (id == IDC_BTN_DELETE_FILES) {
            SetDlgItemTextA(hwnd, IDC_ALIAS, "");
            SetDlgItemTextA(hwnd, IDC_BANNER, HAVOK_LOGOUT_REMINDER_BANNER);
            g_pendingLogoutCode[0] = '\0';
            if (AppUI_QueueTask(app, TASK_LOGOUT_DELETE, -1, NULL, NULL, NULL, 0)) {
                append_log_line(hwnd, "[HAVOK] Deleting user files & logging off...");
            }
        }
    } else if (msg == WM_CLOSE) {
        int choice = MessageBoxA(
            hwnd,
            "Do you want to DELETE your public files before exiting?\n\n"
            "Yes = Delete files on server and exit\n"
            "No = Enter verification number, Save to Public, and exit\n"
            "Cancel = Return to HAVOK",
            "HAVOK // Exit Confirmation",
            MB_YESNOCANCEL | MB_ICONQUESTION
        );

        if (choice == IDCANCEL) {
            return 0; /* Keep window open */
        }

        if (choice == IDYES) {
            KillTimer(hwnd, IDT_AUTO_SYNC);
            SetDlgItemTextA(hwnd, IDC_ALIAS, "");
            SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Deleting user files and logging off...");
            g_pendingCloseAfterLogout = 1;
            AppUI_QueueTask(app, TASK_LOGOUT_DELETE, -1, NULL, NULL, NULL, 0);
            return 0;
        }

        if (choice == IDNO) {
            /* AppUI_QueueTask(..., TASK_LOGOUT_KEEP, ..., 0) opens the random-number input box */
            if (AppUI_QueueTask(app, TASK_LOGOUT_KEEP, -1, NULL, NULL, NULL, 0)) {
                KillTimer(hwnd, IDT_AUTO_SYNC);
                SetDlgItemTextA(hwnd, IDC_ALIAS, "");
                SetDlgItemTextA(hwnd, IDC_BANNER, "[HAVOK] Saving to public server and logging off...");
                g_pendingCloseAfterLogout = 1;
            }
            return 0;
        }

        return 0;

    } else if (msg == WM_DESTROY) {
        if (g_brHavokBg)    { DeleteObject(g_brHavokBg);    g_brHavokBg = NULL; }
        if (g_brHavokPanel) { DeleteObject(g_brHavokPanel); g_brHavokPanel = NULL; }
        if (g_hfHavokUI)    { DeleteObject(g_hfHavokUI);    g_hfHavokUI = NULL; }
        if (g_hfHavokBold)  { DeleteObject(g_hfHavokBold);  g_hfHavokBold = NULL; }
        PostQuitMessage(0);
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static int app_run_impl(AppWindow* self, int nCmdShow) {
    MSG msg;

    if (!self || !self->hwnd) {
        return 1;
    }

    ShowWindow(self->hwnd, nCmdShow);
    UpdateWindow(self->hwnd);
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}

static void app_destroy_impl(AppWindow* self) {
    if (self == NULL) {
        return;
    }
    if (self->node) {
        self->node->Destroy(self->node);
    }
    AppUI_Free();
    free(self);
}

AppWindow* AppWindow_Create(HINSTANCE hInst) {
    AppWindow* app = (AppWindow*)calloc(1, sizeof(AppWindow));
    WNDCLASSA wc;
    HWND hwnd;

    if (app == NULL) {
        return NULL;
    }

    AppUI_Init();
    memset(&wc, 0, sizeof(wc));
    app->node = StarMapNode_Create(
        "AKfycbybTUTzinZn14LN2ZuzOctmX7vIr0hh4Fem3QSsmIPQlAFeTVHY-okTCvfWMEHHpjv75Q"
    );
    app->Run = app_run_impl;
    app->Destroy = app_destroy_impl;

    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = NULL;
    wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(IDI_APP_ICON));
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "HavokStarMap3DClass";
    RegisterClassA(&wc);

    RECT wa;
    int winW = 1280;
    int winH = 900;
    int posX = 50;
    int posY = 50;

    if (SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0)) {
        posX = wa.left + ((wa.right - wa.left) - winW) / 2;
        posY = wa.top + ((wa.bottom - wa.top) - winH) / 2;
        if (posX < wa.left) posX = wa.left;
        if (posY < wa.top)  posY = wa.top;
    }

    hwnd = CreateWindowA(
        wc.lpszClassName,
        "HAVOK - Stargate",
        WS_OVERLAPPEDWINDOW,
        posX, posY, winW, winH,
        NULL, NULL, hInst, app
    );

    app->hwnd = hwnd;

    if (hwnd != NULL) {
        apply_win11_dark_chrome(hwnd);
        SetWindowTextA(hwnd, "HAVOK - Stargate");
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    return app;
}

