#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "advapi32.lib")

#define IDC_EDIT_DIR     1001
#define IDC_CHK_DESKTOP  1002
#define IDC_CHK_LAUNCH   1003
#define IDC_BTN_INSTALL  1004
#define IDC_STATUS       1005

static void detect_program_files_havok_dir(char* out_dir, size_t out_sz) {
    char base[MAX_PATH] = { 0 };
    DWORD len;

    len = GetEnvironmentVariableA("ProgramW6432", base, sizeof(base));
    if (len > 0 && len < sizeof(base) && GetFileAttributesA(base) != INVALID_FILE_ATTRIBUTES) {
        snprintf(out_dir, out_sz, "%s%cHAVOK", base, 0x5C);
        return;
    }

    len = GetEnvironmentVariableA("ProgramFiles", base, sizeof(base));
    if (len > 0 && len < sizeof(base) && GetFileAttributesA(base) != INVALID_FILE_ATTRIBUTES) {
        snprintf(out_dir, out_sz, "%s%cHAVOK", base, 0x5C);
        return;
    }

    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_PROGRAM_FILES, NULL, SHGFP_TYPE_CURRENT, base)) &&
        base[0] != '\0') {
        snprintf(out_dir, out_sz, "%s%cHAVOK", base, 0x5C);
        return;
    }

    if (GetWindowsDirectoryA(base, sizeof(base)) >= 3) {
        base[3] = '\0';
        snprintf(out_dir, out_sz, "%sProgram Files%cHAVOK", base, 0x5C);
        return;
    }

    snprintf(out_dir, out_sz, "C:%cProgram Files%cHAVOK", 0x5C, 0x5C);
}

static int extract_rc_to_file(int res_id, const char* out_path, DWORD* err_out) {
    HMODULE hMod = GetModuleHandleA(NULL);
    HRSRC hRes = FindResourceA(hMod, MAKEINTRESOURCEA(res_id), RT_RCDATA);
    HGLOBAL hMem;
    void* ptr;
    DWORD sz;
    HANDLE hFile;
    DWORD written = 0;

    if (err_out) *err_out = 0;
    if (!hRes) {
        if (err_out) *err_out = GetLastError();
        return 0;
    }
    sz = SizeofResource(hMod, hRes);
    hMem = LoadResource(hMod, hRes);
    if (!hMem || sz == 0) {
        if (err_out) *err_out = GetLastError();
        return 0;
    }
    ptr = LockResource(hMem);
    if (!ptr) {
        return 0;
    }

    hFile = CreateFileA(out_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        if (err_out) *err_out = GetLastError();
        return -1;
    }
    WriteFile(hFile, ptr, sz, &written, NULL);
    CloseHandle(hFile);
    return (written == sz) ? 1 : -1;
}

static void create_shortcut(const char* target_exe, const char* work_dir, const char* lnk_path) {
    IShellLinkA* psl = NULL;
    IPersistFile* ppf = NULL;
    WCHAR wsz[MAX_PATH];

    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                   &IID_IShellLinkA, (void**)&psl))) {
        psl->lpVtbl->SetPath(psl, target_exe);
        psl->lpVtbl->SetWorkingDirectory(psl, work_dir);
        psl->lpVtbl->SetDescription(psl, "HAVOK");

        if (SUCCEEDED(psl->lpVtbl->QueryInterface(psl, &IID_IPersistFile, (void**)&ppf))) {
            MultiByteToWideChar(CP_ACP, 0, lnk_path, -1, wsz, MAX_PATH);
            ppf->lpVtbl->Save(ppf, wsz, TRUE);
            ppf->lpVtbl->Release(ppf);
        }
        psl->lpVtbl->Release(psl);
    }
}

static void register_uninstall_key(const char* install_dir, const char* exe_path) {
    HKEY hKey;
    char subkey[256];
    snprintf(subkey, sizeof(subkey),
             "Software%cMicrosoft%cWindows%cCurrentVersion%cUninstall%cHAVOK_StarMap",
             0x5C, 0x5C, 0x5C, 0x5C, 0x5C);

    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, subkey, 0, NULL, 0, KEY_WRITE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        const char* name = "HAVOK";
        const char* pub  = "HAVOK";
        const char* ver  = "1.0.0";
        char uninst[MAX_PATH + 128];
        snprintf(uninst, sizeof(uninst), "cmd.exe /c rmdir /s /q %c%s%c & reg delete %cHKLM%c%s%c /f",
                 0x22, install_dir, 0x22, 0x22, 0x5C, subkey, 0x22);

        RegSetValueExA(hKey, "DisplayName", 0, REG_SZ, (const BYTE*)name, (DWORD)strlen(name) + 1);
        RegSetValueExA(hKey, "Publisher", 0, REG_SZ, (const BYTE*)pub, (DWORD)strlen(pub) + 1);
        RegSetValueExA(hKey, "DisplayVersion", 0, REG_SZ, (const BYTE*)ver, (DWORD)strlen(ver) + 1);
        RegSetValueExA(hKey, "InstallLocation", 0, REG_SZ, (const BYTE*)install_dir, (DWORD)strlen(install_dir) + 1);
        RegSetValueExA(hKey, "DisplayIcon", 0, REG_SZ, (const BYTE*)exe_path, (DWORD)strlen(exe_path) + 1);
        RegSetValueExA(hKey, "UninstallString", 0, REG_SZ, (const BYTE*)uninst, (DWORD)strlen(uninst) + 1);
        RegCloseKey(hKey);
    }
}
static void replace_all_str(char* buf, size_t cap, const char* token, const char* val) {
    char tmp[16384];
    char* pos;
    size_t tlen = strlen(token);
    size_t vlen = strlen(val);

    while ((pos = strstr(buf, token)) != NULL) {
        size_t prefix = (size_t)(pos - buf);
        if (prefix + vlen + strlen(pos + tlen) + 1 >= sizeof(tmp) ||
            prefix + vlen + strlen(pos + tlen) + 1 >= cap) {
            break;
        }
        memcpy(tmp, buf, prefix);
        memcpy(tmp + prefix, val, vlen);
        snprintf(tmp + prefix + vlen, sizeof(tmp) - prefix - vlen, "%s", pos + tlen);
        snprintf(buf, cap, "%s", tmp);
    }
}


static void escape_reg_slashes(const char* src, char* dst, size_t dst_sz) {
    size_t j = 0;
    size_t i;
    for (i = 0; src[i] != '\0' && j + 2 < dst_sz; ++i) {
        if (src[i] == 0x5C) {
            dst[j++] = 0x5C;
            dst[j++] = 0x5C;
        } else {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

static int write_expanded_rc_file(int res_id, const char* out_path,
                                  const char* inst_dir, const char* exe_path,
                                  const char* dl_dir, int escape_slashes) {
    HMODULE hMod = GetModuleHandleA(NULL);
    HRSRC hRes = FindResourceA(hMod, MAKEINTRESOURCEA(res_id), RT_RCDATA);
    HGLOBAL hMem;
    void* ptr;
    DWORD sz;
    char buf[16384] = { 0 };
    char d_val[MAX_PATH * 2], e_val[MAX_PATH * 2], dl_val[MAX_PATH * 2];
    HANDLE hFile;
    DWORD written = 0;

    if (!hRes) return 0;
    sz = SizeofResource(hMod, hRes);
    hMem = LoadResource(hMod, hRes);
    if (!hMem || sz == 0 || sz >= sizeof(buf)) return 0;
    ptr = LockResource(hMem);
    if (!ptr) return 0;

    memcpy(buf, ptr, sz);
    buf[sz] = '\0';

    if (escape_slashes) {
        escape_reg_slashes(inst_dir, d_val, sizeof(d_val));
        escape_reg_slashes(exe_path, e_val, sizeof(e_val));
        escape_reg_slashes(dl_dir, dl_val, sizeof(dl_val));
    } else {
        strcpy_s(d_val, sizeof(d_val), inst_dir);
        strcpy_s(e_val, sizeof(e_val), exe_path);
        strcpy_s(dl_val, sizeof(dl_val), dl_dir);
    }

    replace_all_str(buf, sizeof(buf), "{{INSTALL_DIR}}", d_val);
    replace_all_str(buf, sizeof(buf), "{{EXE_PATH}}", e_val);
    replace_all_str(buf, sizeof(buf), "{{USER_DOWNLOADS}}", dl_val);

    hFile = CreateFileA(out_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return 0;
    WriteFile(hFile, buf, (DWORD)strlen(buf), &written, NULL);
    CloseHandle(hFile);
    return 1;
}
static void append_system_path_and_env(const char* install_dir) {
    HKEY hKey;
    char env_key[256];
    snprintf(env_key, sizeof(env_key),
             "SYSTEM%cCurrentControlSet%cControl%cSession Manager%cEnvironment",
             0x5C, 0x5C, 0x5C, 0x5C);

    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, env_key, 0, KEY_READ | KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        size_t cap = 32768;
        char* cur_path = (char*)calloc(1, cap);
        DWORD sz = (DWORD)(cap - 1);
        DWORD type = 0;

        RegSetValueExA(hKey, "HAVOK_HOME", 0, REG_SZ,
                       (const BYTE*)install_dir, (DWORD)strlen(install_dir) + 1);

        if (cur_path != NULL) {
            if (RegQueryValueExA(hKey, "Path", NULL, &type, (BYTE*)cur_path, &sz) == ERROR_SUCCESS) {
                cur_path[cap - 1] = '\0';
                if (strstr(cur_path, install_dir) == NULL) {
                    size_t cur_len = strlen(cur_path);
                    size_t add_len = strlen(install_dir);
                    if (cur_len + add_len + 4 < cap) {
                        if (cur_len > 0 && cur_path[cur_len - 1] != ';') {
                            cur_path[cur_len++] = ';';
                            cur_path[cur_len] = '\0';
                        }
                        memcpy(cur_path + cur_len, install_dir, add_len + 1);
                        RegSetValueExA(hKey, "Path", 0, REG_EXPAND_SZ,
                                       (const BYTE*)cur_path, (DWORD)strlen(cur_path) + 1);
                    }
                }
            }
            free(cur_path);
        }
        RegCloseKey(hKey);

        SendMessageTimeoutA(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                            (LPARAM)"Environment", SMTO_ABORTIFHUNG, 1000, NULL);
    }
}

static void install_full_environment(const char* install_dir, const char* exe_path) {
    char ini_path[MAX_PATH] = { 0 };
    char bat_path[MAX_PATH] = { 0 };
    char reg_path[MAX_PATH] = { 0 };
    char dl_dir[MAX_PATH]   = { 0 };
    char prof[MAX_PATH]     = { 0 };

    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_PROFILE, NULL, 0, prof)) && prof[0] != '\0') {
        snprintf(dl_dir, sizeof(dl_dir), "%s%cDownloads%cHAVOK", prof, 0x5C, 0x5C);
    } else {
        snprintf(dl_dir, sizeof(dl_dir), "%s%cdownloads", install_dir, 0x5C);
    }
    SHCreateDirectoryExA(NULL, dl_dir, NULL);

    snprintf(ini_path, sizeof(ini_path), "%s%chavok.ini", install_dir, 0x5C);
    snprintf(bat_path, sizeof(bat_path), "%s%chavok_env.bat", install_dir, 0x5C);
    snprintf(reg_path, sizeof(reg_path), "%s%chavok_env.reg", install_dir, 0x5C);

    write_expanded_rc_file(201, ini_path, install_dir, exe_path, dl_dir, 0);
    write_expanded_rc_file(202, bat_path, install_dir, exe_path, dl_dir, 0);
    if (write_expanded_rc_file(203, reg_path, install_dir, exe_path, dl_dir, 1)) {
        STARTUPINFOA si = { sizeof(si) };
        PROCESS_INFORMATION proc_info = { 0 };
        char cmd[MAX_PATH + 32];
        snprintf(cmd, sizeof(cmd), "reg.exe import %c%s%c", 0x22, reg_path, 0x22);
        if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &proc_info)) {
            WaitForSingleObject(proc_info.hProcess, 15000);
            CloseHandle(proc_info.hProcess);
            CloseHandle(proc_info.hThread);
        }
    }

    /* Create havok.cmd shim so typing "havok" in CMD or PowerShell launches havok_win64.exe */
    {
        char shim_path[MAX_PATH] = { 0 };
        char shim_body[MAX_PATH + 64];
        HANDLE hShim;
        DWORD written = 0;

        snprintf(shim_path, sizeof(shim_path), "%s%chavok.cmd", install_dir, 0x5C);
        snprintf(shim_body, sizeof(shim_body), "@echo off\r\nstart \"\" /D %c%s%c %c%s%c %%*\r\n",
                 0x22, install_dir, 0x22, 0x22, exe_path, 0x22);

        hShim = CreateFileA(shim_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hShim != INVALID_HANDLE_VALUE) {
            WriteFile(hShim, shim_body, (DWORD)strlen(shim_body), &written, NULL);
            CloseHandle(hShim);
        }
    }

    append_system_path_and_env(install_dir);
}
static void run_install(HWND hwnd) {
    char install_dir[MAX_PATH]   = { 0 };
    char exe_path[MAX_PATH]      = { 0 };
    char dll_path[MAX_PATH]      = { 0 };
    char json_dll_path[MAX_PATH] = { 0 };
    char redist_path[MAX_PATH]   = { 0 };
    char tmp_dir[MAX_PATH]       = { 0 };
    char link_path[MAX_PATH]     = { 0 };
    DWORD err_exe = 0, err_dll = 0, err_json_dll = 0;
    int r_exe, r_dll, r_json_dll, r_redist;

    GetDlgItemTextA(hwnd, IDC_EDIT_DIR, install_dir, sizeof(install_dir));
    if (install_dir[0] == '\0') {
        MessageBoxA(hwnd, "Please enter a valid install folder.", "HAVOK Setup", MB_OK | MB_ICONWARNING);
        return;
    }

    EnableWindow(GetDlgItem(hwnd, IDC_BTN_INSTALL), FALSE);
    SetDlgItemTextA(hwnd, IDC_STATUS, "Step 1/5: Extracting binaries...");
    UpdateWindow(hwnd);

    SHCreateDirectoryExA(NULL, install_dir, NULL);

    snprintf(exe_path, sizeof(exe_path), "%s%chavok_win64.exe", install_dir, 0x5C);
    snprintf(dll_path, sizeof(dll_path), "%s%clibcurl-x64.dll", install_dir, 0x5C);
    snprintf(json_dll_path, sizeof(json_dll_path), "%s%cdc2cjson.dll", install_dir, 0x5C);

    r_exe      = extract_rc_to_file(101, exe_path, &err_exe);
    r_dll      = extract_rc_to_file(102, dll_path, &err_dll);
    r_json_dll = extract_rc_to_file(104, json_dll_path, &err_json_dll);

    if (r_exe != 1 || r_dll == -1 || r_json_dll != 1) {
        char msg[320];
        snprintf(msg, sizeof(msg),
                 "Failed to write files (exe=%d err=%lu, curl=%d err=%lu, dc2cjson=%d err=%lu).",
                 r_exe, (unsigned long)err_exe,
                 r_dll, (unsigned long)err_dll,
                 r_json_dll, (unsigned long)err_json_dll);
        MessageBoxA(hwnd, msg, "HAVOK Setup Error", MB_OK | MB_ICONERROR);
        EnableWindow(GetDlgItem(hwnd, IDC_BTN_INSTALL), TRUE);
        SetDlgItemTextA(hwnd, IDC_STATUS, "Installation failed.");
        return;
    }

    SetDlgItemTextA(hwnd, IDC_STATUS, "Step 2/5: Checking VC++ runtime...");
    UpdateWindow(hwnd);

    if (GetTempPathA(MAX_PATH, tmp_dir) > 0) {
        snprintf(redist_path, sizeof(redist_path), "%shavok_vc_redist.x64.exe", tmp_dir);
        r_redist = extract_rc_to_file(103, redist_path, NULL);
        if (r_redist == 1) {
            STARTUPINFOA si = { sizeof(si) };
            PROCESS_INFORMATION proc_info = { 0 };
            char cmd[MAX_PATH + 64];
            snprintf(cmd, sizeof(cmd), "%c%s%c /install /quiet /norestart", 0x22, redist_path, 0x22);
            if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &proc_info)) {
                WaitForSingleObject(proc_info.hProcess, 120000);
                CloseHandle(proc_info.hProcess);
                CloseHandle(proc_info.hThread);
            }
            DeleteFileA(redist_path);
        }
    }

    SetDlgItemTextA(hwnd, IDC_STATUS, "Step 3/5: Registering environment...");
    UpdateWindow(hwnd);
    register_uninstall_key(install_dir, exe_path);
    install_full_environment(install_dir, exe_path);

    SetDlgItemTextA(hwnd, IDC_STATUS, "Step 4/5: Creating shortcuts...");
    UpdateWindow(hwnd);
    if (SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) {
        if (IsDlgButtonChecked(hwnd, IDC_CHK_DESKTOP) == BST_CHECKED) {
            char desk[MAX_PATH] = { 0 };
            if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_COMMON_DESKTOPDIRECTORY, NULL, 0, desk)) ||
                SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk))) {
                snprintf(link_path, sizeof(link_path), "%s%cHAVOK StarMap.lnk", desk, 0x5C);
                create_shortcut(exe_path, install_dir, link_path);
            }
        }
        {
            char start_menu[MAX_PATH] = { 0 };
            if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_COMMON_PROGRAMS, NULL, 0, start_menu)) ||
                SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_PROGRAMS, NULL, 0, start_menu))) {
                snprintf(link_path, sizeof(link_path), "%s%cHAVOK StarMap.lnk", start_menu, 0x5C);
                create_shortcut(exe_path, install_dir, link_path);
            }
        }
        CoUninitialize();
    }

    SetDlgItemTextA(hwnd, IDC_STATUS, "Step 5/5: Installation complete!");
    UpdateWindow(hwnd);

    MessageBoxA(hwnd, "HAVOK and its environment have been installed.",
                "HAVOK Setup", MB_OK | MB_ICONINFORMATION);

    if (IsDlgButtonChecked(hwnd, IDC_CHK_LAUNCH) == BST_CHECKED) {
        STARTUPINFOA si = { sizeof(si) };
        PROCESS_INFORMATION proc_info = { 0 };
        char cmd[MAX_PATH + 16];
        snprintf(cmd, sizeof(cmd), "%c%s%c", 0x22, exe_path, 0x22);
        if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, install_dir, &si, &proc_info)) {
            CloseHandle(proc_info.hProcess);
            CloseHandle(proc_info.hThread);
        }
    }

    PostQuitMessage(0);
}



static LRESULT CALLBACK SetupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        char default_dir[MAX_PATH] = { 0 };
        HWND hCtl;

        detect_program_files_havok_dir(default_dir, sizeof(default_dir));

        hCtl = CreateWindowA("STATIC", "HAVOK // 3D Tactical StarMap Installer",
            WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE, 20, 16, 440, 22, hwnd, NULL, NULL, NULL);
        SendMessageA(hCtl, WM_SETFONT, (WPARAM)hf, TRUE);

        hCtl = CreateWindowA("STATIC", "Install Folder (Detected Program Files):",
            WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE, 20, 48, 440, 20, hwnd, NULL, NULL, NULL);
        SendMessageA(hCtl, WM_SETFONT, (WPARAM)hf, TRUE);

        hCtl = CreateWindowA("EDIT", default_dir,
            WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 20, 72, 440, 26, hwnd, (HMENU)IDC_EDIT_DIR, NULL, NULL);
        SendMessageA(hCtl, WM_SETFONT, (WPARAM)hf, TRUE);

        hCtl = CreateWindowA("BUTTON", "Create Desktop Shortcut",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 20, 110, 210, 22, hwnd, (HMENU)IDC_CHK_DESKTOP, NULL, NULL);
        SendMessageA(hCtl, WM_SETFONT, (WPARAM)hf, TRUE);
        CheckDlgButton(hwnd, IDC_CHK_DESKTOP, BST_CHECKED);

        hCtl = CreateWindowA("BUTTON", "Launch HAVOK after install",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 240, 110, 220, 22, hwnd, (HMENU)IDC_CHK_LAUNCH, NULL, NULL);
        SendMessageA(hCtl, WM_SETFONT, (WPARAM)hf, TRUE);
        CheckDlgButton(hwnd, IDC_CHK_LAUNCH, BST_CHECKED);

        hCtl = CreateWindowA("STATIC", "Ready to install.",
            WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE, 20, 148, 300, 24, hwnd, (HMENU)IDC_STATUS, NULL, NULL);
        SendMessageA(hCtl, WM_SETFONT, (WPARAM)hf, TRUE);

        hCtl = CreateWindowA("BUTTON", "Install",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 340, 144, 120, 30, hwnd, (HMENU)IDC_BTN_INSTALL, NULL, NULL);
        SendMessageA(hCtl, WM_SETFONT, (WPARAM)hf, TRUE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_BTN_INSTALL) {
            run_install(hwnd);
            return 0;
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    WNDCLASSA wc = { 0 };
    RECT wa;
    int winW = 496, winH = 228;
    int posX = 200, posY = 200;
    HWND hwnd;
    MSG msg;

    (void)hPrev;
    (void)lpCmd;

    if (!IsUserAnAdmin()) {
        char self_path[MAX_PATH];
        if (GetModuleFileNameA(NULL, self_path, MAX_PATH) > 0) {
            SHELLEXECUTEINFOA sei = { sizeof(sei) };
            sei.lpVerb = "runas";
            sei.lpFile = self_path;
            sei.nShow  = nShow;
            if (ShellExecuteExA(&sei)) {
                return 0;
            }
        }
    }

    wc.lpfnWndProc   = SetupWndProc;
    wc.hInstance     = hInst;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "HavokSetupClass";
    RegisterClassA(&wc);

    if (SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0)) {
        posX = wa.left + ((wa.right - wa.left) - winW) / 2;
        posY = wa.top + ((wa.bottom - wa.top) - winH) / 2;
    }

    hwnd = CreateWindowA(
        wc.lpszClassName,
        "HAVOK 1.0.0 Setup",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        posX, posY, winW, winH,
        NULL, NULL, hInst, NULL
    );
    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
