#include "igo.h"
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tlhelp32.h>

/* Shared helpers expected by backend modules */
void igo_wide_to_utf8(const wchar_t *wstr, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return;
    if (!wstr) { out[0] = '\0'; return; }
    int n = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out, (int)out_cap, NULL, NULL);
    if (n <= 0) out[0] = '\0';
    else out[out_cap - 1] = '\0';
}

void igo_json_print_escaped(FILE *out, const char *s) {
    fputc('"', out);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            switch (*p) {
                case '"':  fputs("\\\"", out); break;
                case '\\': fputs("\\\\", out); break;
                case '\b': fputs("\\b", out); break;
                case '\f': fputs("\\f", out); break;
                case '\n': fputs("\\n", out); break;
                case '\r': fputs("\\r", out); break;
                case '\t': fputs("\\t", out); break;
                default:
                    if (*p < 0x20) fprintf(out, "\\u%04x", (unsigned int)*p);
                    else fputc(*p, out);
                    break;
            }
        }
    }
    fputc('"', out);
}

const char *igo_status_str(igo_status_t st) {
    switch (st) {
        case IGO_OK: return "ok";
        case IGO_ERR_ACCESS_DENIED: return "access_denied";
        case IGO_ERR_INVALID_ARG: return "invalid_arg";
        case IGO_ERR_IO: return "io_error";
        case IGO_ERR_NOT_FOUND: return "not_found";
        default: return "win32_error";
    }
}

/* Control IDs */
enum {
    IDC_LBL_CPU_GPU = 101,
    IDC_LBL_RAM_IGCL,
    IDC_LBL_SECURITY,
    IDC_CHK_INTEL_GFX = 201,
    IDC_CHK_ASPM,
    IDC_CHK_SWAP_EFFECT,
    IDC_CHK_REG_EXES,
    IDC_EDIT_GAMES_DIR,
    IDC_BTN_BROWSE_GAMES,
    IDC_CHK_GAME_DVR_OFF,
    IDC_CHK_GAME_MODE,
    IDC_CHK_MMCSS,
    IDC_CHK_DWM_LIGHT,
    IDC_CHK_UWP_BG_OFF,
    IDC_LBL_SHADER_INFO = 301,
    IDC_BTN_CLEAR_SHADERS,
    IDC_EDIT_DXVK_DIR,
    IDC_BTN_BROWSE_DXVK,
    IDC_BTN_DEPLOY_DXVK,
    IDC_LBL_DXVK_WARN,
    IDC_COMBO_PROC,
    IDC_BTN_REFRESH_PROC,
    IDC_BTN_BOOST_PROC,
    IDC_EDIT_LOG,
    IDC_BTN_RECOMMENDED = 401,
    IDC_BTN_REFRESH,
    IDC_BTN_RESTORE,
    IDC_BTN_APPLY,
    IDC_CHK_MONITOR_PROCESS,
    IDC_CHK_STARTUP
};

#define WM_IGO_TRAY (WM_APP + 1)
#define WM_IGO_RESTORE (WM_APP + 2)
#define IGO_TRAY_ID 1
#define IGO_TIMER_ID 1
#define IGO_SETTINGS_KEY L"Software\\IntelGraphicsOptimizer"

static int g_dpi = 96;
static HFONT g_font_norm = NULL;
static HFONT g_font_bold = NULL;
static HFONT g_font_title = NULL;
static HBRUSH g_bg_brush = NULL;

static HWND g_hwnd = NULL;
static HWND g_lbl_cpu_gpu = NULL;
static HWND g_lbl_ram_igcl = NULL;
static HWND g_lbl_security = NULL;

static HWND g_chk[9] = {0};
static HWND g_edit_games_dir = NULL;
static HWND g_edit_dxvk_dir = NULL;
static HWND g_lbl_shader_info = NULL;
static HWND g_lbl_dxvk_warn = NULL;
static HWND g_combo_proc = NULL;
static HWND g_edit_log = NULL;
static HWND g_chk_monitor = NULL;
static HWND g_chk_startup = NULL;
static bool g_tray_icon_visible = false;
static bool g_monitoring_enabled = false;
static uint32_t g_last_monitored_count = 0;
static wchar_t g_monitor_process[256] = {0};

static int S(int px) {
    return MulDiv(px, g_dpi, 96);
}

static void utf8_to_wide(const char *s, wchar_t *out, int cap) {
    if (!out || cap <= 0) return;
    if (!s) { out[0] = L'\0'; return; }
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap) <= 0) out[0] = L'\0';
    out[cap - 1] = L'\0';
}

static void append_log(const wchar_t *msg) {
    if (!g_edit_log || !msg) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[1024];
    _snwprintf(line, sizeof(line) / sizeof(line[0]), L"[%02u:%02u:%02u] %ls\r\n",
               st.wHour, st.wMinute, st.wSecond, msg);
    int len = GetWindowTextLengthW(g_edit_log);
    SendMessageW(g_edit_log, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(g_edit_log, EM_REPLACESEL, FALSE, (LPARAM)line);
}

static void get_default_backup_path(wchar_t *out, size_t cap) {
    wchar_t exe[MAX_PATH * 2];
    DWORD len = GetModuleFileNameW(NULL, exe, (DWORD)(sizeof(exe) / sizeof(exe[0])));
    if (len > 0 && len < MAX_PATH * 2) {
        wchar_t *slash = wcsrchr(exe, L'\\');
        if (slash) {
            *(slash + 1) = L'\0';
            _snwprintf(out, cap, L"%lsigo-backend-backup.ini", exe);
            return;
        }
    }
    wcsncpy(out, L"igo-backend-backup.ini", cap - 1);
    out[cap - 1] = L'\0';
}

static bool browse_folder(HWND owner, const wchar_t *title, wchar_t *out, size_t cap) {
    BROWSEINFOW bi;
    memset(&bi, 0, sizeof(bi));
    bi.hwndOwner = owner;
    bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return false;
    wchar_t path[MAX_PATH * 2];
    BOOL ok = SHGetPathFromIDListW(pidl, path);
    CoTaskMemFree(pidl);
    if (ok) {
        wcsncpy(out, path, cap - 1);
        out[cap - 1] = L'\0';
        return true;
    }
    return false;
}

static bool browse_executable(HWND owner, wchar_t *out, size_t cap) {
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Executable files (*.exe)\0*.exe\0All files (*.*)\0*.*\0\0";
    ofn.lpstrFile = out;
    ofn.nMaxFile = (DWORD)cap;
    ofn.lpstrTitle = L"Select the game's executable";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    out[0] = L'\0';
    return GetOpenFileNameW(&ofn) != FALSE;
}

static bool read_setting_string(const wchar_t *name, wchar_t *value, DWORD value_cap) {
    HKEY key;
    DWORD type = 0;
    DWORD size = value_cap * sizeof(wchar_t);
    value[0] = L'\0';
    if (RegOpenKeyExW(HKEY_CURRENT_USER, IGO_SETTINGS_KEY, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    LONG result = RegQueryValueExW(key, name, NULL, &type, (BYTE *)value, &size);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS || type != REG_SZ) {
        value[0] = L'\0';
        return false;
    }
    value[value_cap - 1] = L'\0';
    return true;
}

static bool read_setting_dword(const wchar_t *name, DWORD *value) {
    HKEY key;
    DWORD type = 0;
    DWORD size = sizeof(*value);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, IGO_SETTINGS_KEY, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    LONG result = RegQueryValueExW(key, name, NULL, &type, (BYTE *)value, &size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_DWORD;
}

static bool write_setting_string(const wchar_t *name, const wchar_t *value) {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, IGO_SETTINGS_KEY, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &key, NULL) != ERROR_SUCCESS) return false;
    DWORD size = (DWORD)((wcslen(value) + 1) * sizeof(wchar_t));
    LONG result = RegSetValueExW(key, name, 0, REG_SZ, (const BYTE *)value, size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

static bool write_setting_dword(const wchar_t *name, DWORD value) {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, IGO_SETTINGS_KEY, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &key, NULL) != ERROR_SUCCESS) return false;
    LONG result = RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

static bool set_startup(bool enabled) {
    HKEY key;
    const wchar_t *run_key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    if (RegCreateKeyExW(HKEY_CURRENT_USER, run_key, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &key, NULL) != ERROR_SUCCESS) return false;

    LONG result;
    if (enabled) {
        wchar_t exe[MAX_PATH * 2], command[MAX_PATH * 2 + 32];
        DWORD len = GetModuleFileNameW(NULL, exe, (DWORD)(sizeof(exe) / sizeof(exe[0])));
        if (!len || len >= sizeof(exe) / sizeof(exe[0])) {
            RegCloseKey(key);
            return false;
        }
        _snwprintf(command, sizeof(command) / sizeof(command[0]), L"\"%ls\" --minimized", exe);
        DWORD size = (DWORD)((wcslen(command) + 1) * sizeof(wchar_t));
        result = RegSetValueExW(key, L"IntelGraphicsOptimizer", 0, REG_SZ,
                                (const BYTE *)command, size);
    } else {
        result = RegDeleteValueW(key, L"IntelGraphicsOptimizer");
        if (result == ERROR_FILE_NOT_FOUND) result = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

static bool is_startup_enabled(void) {
    HKEY key;
    DWORD type = 0;
    DWORD size = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    LONG result = RegQueryValueExW(key, L"IntelGraphicsOptimizer", NULL, &type, NULL, &size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_SZ;
}

static bool add_tray_icon(HWND hwnd) {
    if (g_tray_icon_visible) return true;
    NOTIFYICONDATAW nid;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = IGO_TRAY_ID;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_IGO_TRAY;
    nid.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wcscpy(nid.szTip, L"Intel Graphics Optimizer");
    g_tray_icon_visible = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    return g_tray_icon_visible;
}

static void remove_tray_icon(HWND hwnd) {
    if (!g_tray_icon_visible) return;
    NOTIFYICONDATAW nid;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = IGO_TRAY_ID;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_tray_icon_visible = false;
}

static void restore_from_tray(HWND hwnd) {
    remove_tray_icon(hwnd);
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

static uint32_t populate_processes(void) {
    if (!g_combo_proc) return 0;
    wchar_t selected[256] = {0};
    GetWindowTextW(g_combo_proc, selected, 256);
    SendMessageW(g_combo_proc, CB_RESETCONTENT, 0, 0);

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    uint32_t count = 0;

    if (Process32FirstW(snap, &pe)) {
        do {
            size_t len = wcslen(pe.szExeFile);
            if (len > 4 && _wcsicmp(pe.szExeFile + len - 4, L".exe") == 0) {
                if (SendMessageW(g_combo_proc, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)pe.szExeFile) == CB_ERR) {
                    SendMessageW(g_combo_proc, CB_ADDSTRING, 0, (LPARAM)pe.szExeFile);
                    count++;
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    if (selected[0]) {
        LRESULT index = SendMessageW(g_combo_proc, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)selected);
        if (index != CB_ERR) SendMessageW(g_combo_proc, CB_SETCURSEL, (WPARAM)index, 0);
        else SetWindowTextW(g_combo_proc, selected);
    } else if (count > 0) {
        SendMessageW(g_combo_proc, CB_SETCURSEL, 0, 0);
    }
    return count;
}

static void set_chk(int idx, bool val) {
    if (idx >= 0 && idx < 9 && g_chk[idx]) {
        SendMessageW(g_chk[idx], BM_SETCHECK, val ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

static bool get_chk(int idx) {
    if (idx >= 0 && idx < 9 && g_chk[idx]) {
        return SendMessageW(g_chk[idx], BM_GETCHECK, 0, 0) == BST_CHECKED;
    }
    return false;
}

static void refresh_diagnostics(igo_sysinfo_t *out_sys, igo_igcl_info_t *out_igcl,
                                igo_power_state_t *out_pwr, igo_reg_state_t *out_reg,
                                igo_shader_stats_t *out_sh) {
    igo_sysinfo_t sys;
    igo_igcl_info_t igcl;
    igo_power_state_t pwr;
    igo_reg_state_t reg;
    igo_shader_stats_t sh;

    igo_get_sysinfo(&sys);
    igo_igcl_probe(&igcl);
    igo_power_read(&pwr);
    igo_reg_read_state(&reg);
    igo_shader_get_stats(&sh);

    wchar_t wcpu[128], wgpu[128], wver[64], wdate[64];
    utf8_to_wide(sys.cpu_name, wcpu, 128);
    utf8_to_wide(sys.gpu_desc, wgpu, 128);
    utf8_to_wide(sys.gpu_driver_version, wver, 64);
    utf8_to_wide(sys.gpu_driver_date, wdate, 64);

    wchar_t buf[512];
    _snwprintf(buf, 512, L"CPU: %ls   |   GPU: %ls (Driver %ls, %ls)", wcpu, wgpu, wver, wdate);
    SetWindowTextW(g_lbl_cpu_gpu, buf);

    double total_mb = (double)(sh.intel_bytes + sh.d3d_bytes) / (1024.0 * 1024.0);
    _snwprintf(buf, 512,
               L"RAM: %llu MB available / %llu MB total   |   IGCL: %ls (v%u.%u, %u 3D features)   |   GPUPref executables: %u",
               (unsigned long long)sys.ram_avail_mb, (unsigned long long)sys.ram_total_mb,
               igcl.available ? L"Available" : L"Unavailable",
               igcl.version_major, igcl.version_minor, igcl.supported_3d_features,
               reg.registered_exes);
    SetWindowTextW(g_lbl_ram_igcl, buf);

    _snwprintf(buf, 512, L"Security: %ls (VBS/HVCI/Defender are not modified)   |   Administrator: %ls",
               sys.hvci_enabled ? L"HVCI enabled" : L"HVCI disabled",
               sys.is_admin ? L"Yes" : L"No");
    SetWindowTextW(g_lbl_security, buf);

    _snwprintf(buf, 512, L"Intel: %u files (%.1f MB)  |  D3D: %u files (%.1f MB)  |  Total: %.1f MB",
               sh.intel_files, (double)sh.intel_bytes / (1024.0 * 1024.0),
               sh.d3d_files, (double)sh.d3d_bytes / (1024.0 * 1024.0), total_mb);
    SetWindowTextW(g_lbl_shader_info, buf);

    set_chk(0, pwr.intel_gfx_ac == 2);
    set_chk(1, pwr.pcie_aspm_ac == 0);
    set_chk(2, reg.swap_effect_upgrade);
    set_chk(3, reg.registered_exes > 0);
    set_chk(4, !reg.game_dvr_enabled);
    set_chk(5, reg.auto_game_mode_enabled);
    set_chk(6, reg.mmcss_priority >= 6 && reg.system_responsiveness <= 10);
    set_chk(7, !reg.enable_transparency && !reg.taskbar_animations && !reg.enable_aero_peek);
    set_chk(8, reg.uwp_bg_disabled);

    if (out_sys) *out_sys = sys;
    if (out_igcl) *out_igcl = igcl;
    if (out_pwr) *out_pwr = pwr;
    if (out_reg) *out_reg = reg;
    if (out_sh) *out_sh = sh;
}

static HWND make_ctrl(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex_style,
                      int x, int y, int w, int h, int id, HFONT font) {
    HWND hWnd = CreateWindowExW(ex_style, cls, text, WS_CHILD | WS_VISIBLE | style,
                                S(x), S(y), S(w), S(h), g_hwnd, (HMENU)(INT_PTR)id,
                                GetModuleHandleW(NULL), NULL);
    if (hWnd && font) SendMessageW(hWnd, WM_SETFONT, (WPARAM)font, TRUE);
    return hWnd;
}

static bool build_ui(HWND hwnd) {
    g_hwnd = hwnd;
    HDC hdc = GetDC(hwnd);
    if (hdc) {
        g_dpi = GetDeviceCaps(hdc, LOGPIXELSX);
        if (g_dpi <= 0) g_dpi = 96;
        ReleaseDC(hwnd, hdc);
    }

    g_bg_brush = CreateSolidBrush(RGB(245, 247, 250));
    g_font_norm = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_font_bold = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_font_title = CreateFontW(-S(16), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    /* Header: Diagnostics */
    make_ctrl(L"BUTTON", L" System Diagnostics ", BS_GROUPBOX, 0, 14, 10, 872, 92, 0, g_font_bold);
    g_lbl_cpu_gpu = make_ctrl(L"STATIC", L"Loading...", SS_LEFT | SS_NOPREFIX, 0, 28, 32, 844, 18, IDC_LBL_CPU_GPU, g_font_norm);
    g_lbl_ram_igcl = make_ctrl(L"STATIC", L"Loading...", SS_LEFT | SS_NOPREFIX, 0, 28, 54, 844, 18, IDC_LBL_RAM_IGCL, g_font_norm);
    g_lbl_security = make_ctrl(L"STATIC", L"Loading...", SS_LEFT | SS_NOPREFIX, 0, 28, 76, 844, 18, IDC_LBL_SECURITY, g_font_bold);

    /* Left Column: Selectable Optimizations */
    make_ctrl(L"BUTTON", L" Selectable Optimizations (AC / Gaming) ", BS_GROUPBOX, 0, 14, 110, 446, 488, 0, g_font_bold);

    make_ctrl(L"STATIC", L"Power (plugged in only; battery settings are preserved):", SS_LEFT, 0, 28, 134, 418, 18, 0, g_font_bold);
    g_chk[0] = make_ctrl(L"BUTTON", L"Intel(R) Graphics Power Plan -> Maximum Performance", BS_AUTOCHECKBOX, 0, 28, 156, 418, 22, IDC_CHK_INTEL_GFX, g_font_norm);
    g_chk[1] = make_ctrl(L"BUTTON", L"PCI Express ASPM -> Off (reduced NVMe latency)", BS_AUTOCHECKBOX, 0, 28, 180, 418, 22, IDC_CHK_ASPM, g_font_norm);

    make_ctrl(L"STATIC", L"DirectX, Shaders, and Games:", SS_LEFT, 0, 28, 214, 418, 18, 0, g_font_bold);
    g_chk[2] = make_ctrl(L"BUTTON", L"Windowed-game optimizations (SwapEffectUpgradeEnable)", BS_AUTOCHECKBOX, 0, 28, 236, 418, 22, IDC_CHK_SWAP_EFFECT, g_font_norm);
    g_chk[3] = make_ctrl(L"BUTTON", L"Register games for high-performance GPU (GpuPreference=2)", BS_AUTOCHECKBOX, 0, 28, 260, 418, 22, IDC_CHK_REG_EXES, g_font_norm);

    make_ctrl(L"STATIC", L"Additional game folder (optional):", SS_LEFT, 0, 46, 286, 220, 16, 0, g_font_norm);
    g_edit_games_dir = make_ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_BORDER, 0, 46, 305, 312, 24, IDC_EDIT_GAMES_DIR, g_font_norm);
    make_ctrl(L"BUTTON", L"Browse...", BS_PUSHBUTTON, 0, 364, 305, 82, 24, IDC_BTN_BROWSE_GAMES, g_font_norm);

    g_chk[4] = make_ctrl(L"BUTTON", L"Disable Game DVR / background capture", BS_AUTOCHECKBOX, 0, 28, 340, 418, 22, IDC_CHK_GAME_DVR_OFF, g_font_norm);
    g_chk[5] = make_ctrl(L"BUTTON", L"Enable Game Mode", BS_AUTOCHECKBOX, 0, 28, 364, 418, 22, IDC_CHK_GAME_MODE, g_font_norm);

    make_ctrl(L"STATIC", L"System and Interface:", SS_LEFT, 0, 28, 398, 418, 18, 0, g_font_bold);
    g_chk[6] = make_ctrl(L"BUTTON", L"MMCSS gaming priority (High + SystemResponsiveness=10)", BS_AUTOCHECKBOX, 0, 28, 420, 418, 22, IDC_CHK_MMCSS, g_font_norm);
    g_chk[7] = make_ctrl(L"BUTTON", L"Reduce DWM load (transparency, animations, Aero Peek)", BS_AUTOCHECKBOX, 0, 28, 444, 418, 22, IDC_CHK_DWM_LIGHT, g_font_norm);
    g_chk[8] = make_ctrl(L"BUTTON", L"Disable background UWP (Store) apps", BS_AUTOCHECKBOX, 0, 28, 468, 418, 22, IDC_CHK_UWP_BG_OFF, g_font_norm);

    make_ctrl(L"STATIC", L"Tip: use Ultra Performance thermal mode while gaming on AC power.",
              SS_LEFT, 0, 28, 504, 418, 36, 0, g_font_norm);

    /* Right Column: On-demand Gaming Tools + Log */
    make_ctrl(L"BUTTON", L" Shader Cache (Intel + D3D) ", BS_GROUPBOX, 0, 472, 110, 414, 86, 0, g_font_bold);
    g_lbl_shader_info = make_ctrl(L"STATIC", L"Loading...", SS_LEFT | SS_NOPREFIX, 0, 486, 134, 386, 18, IDC_LBL_SHADER_INFO, g_font_norm);
    make_ctrl(L"BUTTON", L"Clear Shader Cache", BS_PUSHBUTTON, 0, 486, 158, 180, 26, IDC_BTN_CLEAR_SHADERS, g_font_norm);

    make_ctrl(L"BUTTON", L" DXVK (DirectX 8/9/10/11 -> Vulkan) ", BS_GROUPBOX, 0, 472, 204, 414, 122, 0, g_font_bold);
    make_ctrl(L"STATIC", L"Game executable (DXVK files are installed beside it):", SS_LEFT, 0, 486, 226, 386, 16, 0, g_font_norm);
    g_edit_dxvk_dir = make_ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_BORDER, 0, 486, 245, 296, 24, IDC_EDIT_DXVK_DIR, g_font_norm);
    make_ctrl(L"BUTTON", L"Browse...", BS_PUSHBUTTON, 0, 788, 245, 84, 24, IDC_BTN_BROWSE_DXVK, g_font_norm);
    make_ctrl(L"BUTTON", L"Download & Install DXVK", BS_PUSHBUTTON, 0, 486, 276, 190, 26, IDC_BTN_DEPLOY_DXVK, g_font_norm);
    g_lbl_dxvk_warn = make_ctrl(L"STATIC", L"Offline/single-player only; do not use with anti-cheat.",
                                SS_LEFT, 0, 682, 274, 190, 34, IDC_LBL_DXVK_WARN, g_font_norm);

    make_ctrl(L"BUTTON", L" Game Process Priority and Monitoring ", BS_GROUPBOX, 0, 472, 334, 414, 114, 0, g_font_bold);
    g_combo_proc = make_ctrl(L"COMBOBOX", L"", CBS_DROPDOWN | CBS_SORT | WS_VSCROLL, 0, 486, 358, 220, 200, IDC_COMBO_PROC, g_font_norm);
    make_ctrl(L"BUTTON", L"Refresh", BS_PUSHBUTTON, 0, 712, 357, 74, 24, IDC_BTN_REFRESH_PROC, g_font_norm);
    make_ctrl(L"BUTTON", L"Set HIGH Priority", BS_PUSHBUTTON, 0, 486, 390, 180, 24, IDC_BTN_BOOST_PROC, g_font_norm);
    g_chk_monitor = make_ctrl(L"BUTTON", L"Monitor selected process and apply HIGH priority", BS_AUTOCHECKBOX, 0, 486, 416, 386, 20, IDC_CHK_MONITOR_PROCESS, g_font_norm);
    g_chk_startup = make_ctrl(L"BUTTON", L"Start with Windows (minimized to tray; UAC prompt)", BS_AUTOCHECKBOX, 0, 486, 436, 386, 20, IDC_CHK_STARTUP, g_font_norm);

    make_ctrl(L"BUTTON", L" Operation Log ", BS_GROUPBOX, 0, 472, 452, 414, 146, 0, g_font_bold);
    g_edit_log = make_ctrl(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL | WS_BORDER,
                           0, 486, 474, 386, 112, IDC_EDIT_LOG, g_font_norm);

    /* Bottom Action Bar */
    make_ctrl(L"BUTTON", L"Select Recommended", BS_PUSHBUTTON, 0, 14, 612, 165, 34, IDC_BTN_RECOMMENDED, g_font_norm);
    make_ctrl(L"BUTTON", L"Refresh Diagnostics", BS_PUSHBUTTON, 0, 189, 612, 160, 34, IDC_BTN_REFRESH, g_font_norm);
    make_ctrl(L"BUTTON", L"Restore Backup", BS_PUSHBUTTON, 0, 540, 612, 150, 34, IDC_BTN_RESTORE, g_font_norm);
    make_ctrl(L"BUTTON", L"Apply Selected", BS_DEFPUSHBUTTON, 0, 700, 612, 186, 34, IDC_BTN_APPLY, g_font_bold);

    for (int i = 0; i < 9; i++) {
        if (!g_chk[i]) return false;
    }
    return g_lbl_cpu_gpu && g_lbl_ram_igcl && g_lbl_security && g_edit_games_dir &&
           g_edit_dxvk_dir && g_lbl_shader_info && g_combo_proc && g_edit_log &&
           g_chk_monitor && g_chk_startup;
}

static bool update_monitor_setting(HWND hwnd) {
    bool enabled = SendMessageW(g_chk_monitor, BM_GETCHECK, 0, 0) == BST_CHECKED;
    wchar_t selected[256] = {0};
    GetWindowTextW(g_combo_proc, selected, (int)(sizeof(selected) / sizeof(selected[0])));
    if (enabled && !selected[0]) {
        SendMessageW(g_chk_monitor, BM_SETCHECK, BST_UNCHECKED, 0);
        MessageBoxW(hwnd, L"Select a process before enabling real-time monitoring.",
                    L"Process Monitoring", MB_OK | MB_ICONWARNING);
        return false;
    }

    if ((enabled && !write_setting_string(L"MonitorProcess", selected)) ||
        !write_setting_dword(L"MonitorEnabled", enabled ? 1 : 0)) {
        SendMessageW(g_chk_monitor, BM_SETCHECK, enabled ? BST_UNCHECKED : BST_CHECKED, 0);
        MessageBoxW(hwnd, L"Could not save the process monitoring settings.",
                    L"Process Monitoring", MB_OK | MB_ICONERROR);
        return false;
    }

    g_monitoring_enabled = enabled;
    g_last_monitored_count = 0;
    if (enabled) {
        wcsncpy(g_monitor_process, selected,
                sizeof(g_monitor_process) / sizeof(g_monitor_process[0]) - 1);
        g_monitor_process[(sizeof(g_monitor_process) / sizeof(g_monitor_process[0])) - 1] = L'\0';
        SetTimer(hwnd, IGO_TIMER_ID, 2000, NULL);
        append_log(L"Real-time process monitoring enabled (2-second interval).");
    } else {
        g_monitor_process[0] = L'\0';
        KillTimer(hwnd, IGO_TIMER_ID);
        append_log(L"Real-time process monitoring disabled.");
    }
    return true;
}

static void load_user_settings(HWND hwnd) {
    DWORD enabled = 0;
    read_setting_string(L"MonitorProcess", g_monitor_process,
                        (DWORD)(sizeof(g_monitor_process) / sizeof(g_monitor_process[0])));
    g_monitoring_enabled = read_setting_dword(L"MonitorEnabled", &enabled) && enabled != 0 &&
                           g_monitor_process[0] != L'\0';
    SendMessageW(g_chk_monitor, BM_SETCHECK,
                 g_monitoring_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_chk_startup, BM_SETCHECK,
                 is_startup_enabled() ? BST_CHECKED : BST_UNCHECKED, 0);
    if (g_monitor_process[0]) SetWindowTextW(g_combo_proc, g_monitor_process);
    if (g_monitoring_enabled) SetTimer(hwnd, IGO_TIMER_ID, 2000, NULL);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED) {
                if (add_tray_icon(hwnd)) ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            break;

        case WM_IGO_TRAY:
            if (wParam == IGO_TRAY_ID) {
                if (lParam == WM_LBUTTONDBLCLK) {
                    restore_from_tray(hwnd);
                } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                    HMENU menu = CreatePopupMenu();
                    if (menu) {
                        AppendMenuW(menu, MF_STRING, 1, L"Open Intel Graphics Optimizer");
                        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
                        AppendMenuW(menu, MF_STRING, 2, L"Exit");
                        POINT point;
                        GetCursorPos(&point);
                        SetForegroundWindow(hwnd);
                        TrackPopupMenu(menu, TPM_RIGHTBUTTON, point.x, point.y, 0, hwnd, NULL);
                        DestroyMenu(menu);
                    }
                }
            }
            return 0;

        case WM_IGO_RESTORE:
            restore_from_tray(hwnd);
            return 0;

        case WM_TIMER:
            if (wParam == IGO_TIMER_ID && g_monitoring_enabled && g_monitor_process[0]) {
                uint32_t count = 0;
                igo_status_t status = igo_boost_process(g_monitor_process, &count);
                if (status == IGO_OK && count > 0 && g_last_monitored_count == 0) {
                    wchar_t message[320];
                    _snwprintf(message, 320, L"Detected %ls; HIGH priority applied to %u process(es).",
                               g_monitor_process, count);
                    append_log(message);
                }
                g_last_monitored_count = (status == IGO_OK) ? count : 0;
            }
            return 0;

        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wParam;
            HWND hCtrl = (HWND)lParam;
            SetBkMode(hdc, TRANSPARENT);
            if (hCtrl == g_lbl_security) {
                SetTextColor(hdc, RGB(15, 115, 45));
            } else if (hCtrl == g_lbl_dxvk_warn) {
                SetTextColor(hdc, RGB(175, 70, 15));
            } else {
                SetTextColor(hdc, RGB(28, 32, 38));
            }
            return (LRESULT)g_bg_brush;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == 1 && HIWORD(wParam) == 0) {
                restore_from_tray(hwnd);
                return 0;
            }
            if (id == 2 && HIWORD(wParam) == 0) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDC_COMBO_PROC &&
                (HIWORD(wParam) == CBN_SELCHANGE || HIWORD(wParam) == CBN_EDITCHANGE) &&
                g_monitoring_enabled) {
                wchar_t selected[256] = {0};
                GetWindowTextW(g_combo_proc, selected, 256);
                if (selected[0] && write_setting_string(L"MonitorProcess", selected)) {
                    wcsncpy(g_monitor_process, selected, 255);
                    g_monitor_process[255] = L'\0';
                    g_last_monitored_count = 0;
                } else if (selected[0]) {
                    MessageBoxW(hwnd, L"Could not save the selected process name.",
                                L"Process Monitoring", MB_OK | MB_ICONERROR);
                }
                return 0;
            }
            switch (id) {
                case IDC_BTN_RECOMMENDED:
                    for (int i = 0; i < 9; i++) set_chk(i, true);
                    append_log(L"All 9 recommended optimizations selected.");
                    break;

                case IDC_BTN_REFRESH:
                    refresh_diagnostics(NULL, NULL, NULL, NULL, NULL);
                    populate_processes();
                    append_log(L"Diagnostics and process list refreshed.");
                    break;

                case IDC_BTN_BROWSE_GAMES: {
                    wchar_t dir[MAX_PATH * 2];
                    if (browse_folder(hwnd, L"Select an additional game folder", dir, MAX_PATH * 2)) {
                        SetWindowTextW(g_edit_games_dir, dir);
                    }
                    break;
                }

                case IDC_BTN_BROWSE_DXVK: {
                    wchar_t exe[MAX_PATH * 2];
                    if (browse_executable(hwnd, exe, MAX_PATH * 2)) {
                        SetWindowTextW(g_edit_dxvk_dir, exe);
                    }
                    break;
                }

                case IDC_BTN_CLEAR_SHADERS: {
                    int ans = MessageBoxW(hwnd,
                        L"Clear shader cache files in Intel\\ShaderCache and D3DSCache?\n"
                        L"Files currently in use will be skipped.",
                        L"Clear Shader Cache", MB_YESNO | MB_ICONQUESTION);
                    if (ans == IDYES) {
                        igo_shader_clear_result_t res;
                        igo_status_t st = igo_shader_clear(false, &res);
                        if (st == IGO_OK) {
                            wchar_t msgbuf[256];
                            _snwprintf(msgbuf, 256, L"Cache cleared: %u files removed (%.2f MB), %u in-use files skipped.",
                                       res.removed_files, (double)res.freed_bytes / (1024.0 * 1024.0), res.skipped_files);
                            append_log(msgbuf);
                            refresh_diagnostics(NULL, NULL, NULL, NULL, NULL);
                        } else {
                            append_log(L"Failed to clear the shader cache.");
                        }
                    }
                    break;
                }

                case IDC_BTN_DEPLOY_DXVK: {
                    wchar_t exe[MAX_PATH * 2] = {0};
                    GetWindowTextW(g_edit_dxvk_dir, exe, MAX_PATH * 2);
                    if (exe[0] == L'\0') {
                        MessageBoxW(hwnd, L"Select the game's executable first.",
                                    L"DXVK", MB_OK | MB_ICONWARNING);
                        break;
                    }
                    int answer = MessageBoxW(hwnd,
                        L"The latest official DXVK release will be downloaded and installed beside this executable.\n\n"
                        L"Use DXVK only with offline or single-player games. Do not use it with anti-cheat games.",
                        L"Install DXVK", MB_OKCANCEL | MB_ICONWARNING);
                    if (answer != IDOK) break;

                    EnableWindow(GetDlgItem(hwnd, IDC_BTN_DEPLOY_DXVK), FALSE);
                    append_log(L"Downloading the latest DXVK release from the official GitHub repository...");
                    UpdateWindow(hwnd);
                    wchar_t version[64] = {0};
                    igo_status_t st = igo_install_dxvk(exe, version,
                                                       sizeof(version) / sizeof(version[0]));
                    EnableWindow(GetDlgItem(hwnd, IDC_BTN_DEPLOY_DXVK), TRUE);
                    if (st == IGO_OK) {
                        wchar_t message[256];
                        _snwprintf(message, 256, L"DXVK %ls and dxvk.conf were installed beside the selected game executable.", version);
                        append_log(message);
                        MessageBoxW(hwnd, message,
                                    L"DXVK", MB_OK | MB_ICONINFORMATION);
                    } else {
                        append_log(L"DXVK installation failed. Check the network connection, selected executable, and folder permissions.");
                        MessageBoxW(hwnd, L"DXVK could not be installed. Check your network connection, selected executable, and folder permissions.",
                                    L"DXVK", MB_OK | MB_ICONERROR);
                    }
                    break;
                }

                case IDC_BTN_REFRESH_PROC: {
                    uint32_t cnt = populate_processes();
                    wchar_t msgbuf[128];
                    _snwprintf(msgbuf, 128, L"Process list refreshed (%u executables).", cnt);
                    append_log(msgbuf);
                    break;
                }

                case IDC_BTN_BOOST_PROC: {
                    wchar_t proc[256] = {0};
                    GetWindowTextW(g_combo_proc, proc, 256);
                    if (proc[0] == L'\0') {
                        MessageBoxW(hwnd, L"Select or enter an executable name or PID.", L"Priority", MB_OK | MB_ICONWARNING);
                        break;
                    }
                    uint32_t cnt = 0;
                    igo_status_t st = igo_boost_process(proc, &cnt);
                    if (st == IGO_OK) {
                        wchar_t msgbuf[320];
                        _snwprintf(msgbuf, 320, L"HIGH priority applied to %u process(es) matching %ls.", cnt, proc);
                        append_log(msgbuf);
                    } else {
                        append_log(L"Could not apply priority (process not found or access denied).");
                        MessageBoxW(hwnd, L"Could not change the priority of that process.",
                                    L"Priority", MB_OK | MB_ICONWARNING);
                    }
                    break;
                }

                case IDC_BTN_RESTORE: {
                    int ans = MessageBoxW(hwnd,
                        L"Restore the original settings saved in igo-backend-backup.ini?",
                        L"Restore Backup", MB_YESNO | MB_ICONQUESTION);
                    if (ans == IDYES) {
                        wchar_t bk[MAX_PATH * 2];
                        get_default_backup_path(bk, MAX_PATH * 2);
                        igo_status_t st = igo_backup_restore(bk);
                        if (st == IGO_OK) {
                            append_log(L"Backup restored successfully.");
                            refresh_diagnostics(NULL, NULL, NULL, NULL, NULL);
                            MessageBoxW(hwnd, L"Original settings restored.", L"Restore", MB_OK | MB_ICONINFORMATION);
                        } else if (st == IGO_ERR_NOT_FOUND) {
                            append_log(L"No backup exists yet (this app has not saved any changes).");
                            MessageBoxW(hwnd, L"igo-backend-backup.ini was not found.",
                                        L"Restore", MB_OK | MB_ICONINFORMATION);
                        } else {
                            append_log(L"Failed to restore the backup.");
                        }
                    }
                    break;
                }

                case IDC_BTN_APPLY: {
                    wchar_t bk[MAX_PATH * 2];
                    get_default_backup_path(bk, MAX_PATH * 2);
                    bool bk_created = false;
                    igo_status_t st = igo_backup_create_if_missing(bk, &bk_created);
                    if (st != IGO_OK) {
                        append_log(L"Failed to create a backup before applying changes.");
                        MessageBoxW(hwnd, L"Could not create the safety backup.", L"Error", MB_OK | MB_ICONERROR);
                        break;
                    }
                    if (bk_created) append_log(L"Initial backup saved to igo-backend-backup.ini.");

                    igo_options_t opts = {
                        .intel_gfx_max_perf  = get_chk(0),
                        .pcie_aspm_off       = get_chk(1),
                        .swap_effect_upgrade = get_chk(2),
                        .register_game_exes  = get_chk(3),
                        .disable_game_dvr    = get_chk(4),
                        .enable_game_mode    = get_chk(5),
                        .mmcss_gaming        = get_chk(6),
                        .dwm_lightweight     = get_chk(7),
                        .disable_uwp_bg      = get_chk(8)
                    };

                    wchar_t extra_dir[MAX_PATH * 2] = {0};
                    GetWindowTextW(g_edit_games_dir, extra_dir, MAX_PATH * 2);
                    const wchar_t *dirs[3] = {L"D:\\SteamLibrary\\steamapps\\common", L"D:\\Games", extra_dir};
                    size_t dir_count = (extra_dir[0] != L'\0') ? 3 : 2;
                    uint32_t exes = 0;

                    st = igo_apply_options(&opts, dirs, dir_count, false, &exes);
                    if (st == IGO_OK) {
                        wchar_t msgbuf[256];
                        _snwprintf(msgbuf, 256, L"Optimizations applied (%u games registered for high-performance GPU).", exes);
                        append_log(msgbuf);
                        refresh_diagnostics(NULL, NULL, NULL, NULL, NULL);
                        MessageBoxW(hwnd, msgbuf, L"Intel Graphics Optimizer", MB_OK | MB_ICONINFORMATION);
                    } else {
                        append_log(L"Failed to apply optimizations (check Administrator privileges).");
                        MessageBoxW(hwnd, L"Could not apply optimizations.", L"Error", MB_OK | MB_ICONERROR);
                    }
                    break;
                }

                case IDC_CHK_MONITOR_PROCESS:
                    update_monitor_setting(hwnd);
                    break;

                case IDC_CHK_STARTUP: {
                    bool enabled = SendMessageW(g_chk_startup, BM_GETCHECK, 0, 0) == BST_CHECKED;
                    if (!set_startup(enabled)) {
                        SendMessageW(g_chk_startup, BM_SETCHECK,
                                     is_startup_enabled() ? BST_CHECKED : BST_UNCHECKED, 0);
                        MessageBoxW(hwnd, L"Could not update the Windows startup setting.",
                                    L"Startup", MB_OK | MB_ICONERROR);
                    } else {
                        append_log(enabled ? L"Windows startup enabled; the app will start minimized to the tray."
                                           : L"Windows startup disabled.");
                    }
                    break;
                }
            }
            break;
        }

        case WM_DESTROY:
            KillTimer(hwnd, IGO_TIMER_ID);
            remove_tray_icon(hwnd);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev;
    (void)lpCmd;

    HANDLE instance_mutex = CreateMutexW(NULL, FALSE, L"Local\\IntelGraphicsOptimizerInstance");
    if (!instance_mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"IntelGraphicsOptimizerWnd", NULL);
        if (existing) PostMessageW(existing, WM_IGO_RESTORE, 0, 0);
        CloseHandle(instance_mutex);
        return 0;
    }

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);

    int wargc = 0;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    const wchar_t *verify_json_path = NULL;
    bool start_minimized = false;
    if (wargv && wargc >= 3 && wcscmp(wargv[1], L"--verify-ui") == 0) {
        verify_json_path = wargv[2];
    }
    if (wargv) {
        for (int i = 1; i < wargc; i++) {
            if (wcscmp(wargv[i], L"--minimized") == 0) start_minimized = true;
        }
    }

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.hbrBackground = CreateSolidBrush(RGB(245, 247, 250));
    wc.lpszClassName = L"IntelGraphicsOptimizerWnd";
    RegisterClassExW(&wc);

    HDC screen_dc = GetDC(NULL);
    if (screen_dc) {
        g_dpi = GetDeviceCaps(screen_dc, LOGPIXELSX);
        if (g_dpi <= 0) g_dpi = 96;
        ReleaseDC(NULL, screen_dc);
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = {0, 0, S(900), S(664)};
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    int win_w = rc.right - rc.left;
    int win_h = rc.bottom - rc.top;
    int pos_x = (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2;
    int pos_y = (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2;

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName,
                                L"Intel Graphics Optimizer — Gaming & iGPU Control",
                                style, pos_x, pos_y, win_w, win_h,
                                NULL, NULL, hInst, NULL);
    if (!hwnd || !build_ui(hwnd)) {
        if (wargv) LocalFree(wargv);
        CoUninitialize();
        CloseHandle(instance_mutex);
        return 1;
    }

    igo_sysinfo_t sys;
    igo_igcl_info_t igcl;
    igo_power_state_t pwr;
    igo_reg_state_t reg;
    igo_shader_stats_t sh;
    refresh_diagnostics(&sys, &igcl, &pwr, &reg, &sh);
    uint32_t proc_count = populate_processes();
    load_user_settings(hwnd);
    append_log(L"Ready. Select the optimizations you want and click Apply Selected.");

    if (verify_json_path) {
        FILE *fp = _wfopen(verify_json_path, L"wb");
        int rc_exit = 1;
        if (fp) {
            fprintf(fp,
                    "{\n"
                    "  \"ok\": true,\n"
                    "  \"controls_valid\": true,\n"
                    "  \"hvci_enabled\": %s,\n"
                    "  \"igcl_available\": %s,\n"
                    "  \"checked_intel_gfx\": %s,\n"
                    "  \"checked_aspm\": %s,\n"
                    "  \"checked_swap_effect\": %s,\n"
                    "  \"checked_reg_exes\": %s,\n"
                    "  \"checked_game_dvr_off\": %s,\n"
                    "  \"checked_game_mode\": %s,\n"
                    "  \"checked_mmcss\": %s,\n"
                    "  \"checked_dwm_light\": %s,\n"
                    "  \"checked_uwp_bg_off\": %s,\n"
                    "  \"process_count\": %u\n"
                    "}\n",
                    sys.hvci_enabled ? "true" : "false",
                    igcl.available ? "true" : "false",
                    get_chk(0) ? "true" : "false",
                    get_chk(1) ? "true" : "false",
                    get_chk(2) ? "true" : "false",
                    get_chk(3) ? "true" : "false",
                    get_chk(4) ? "true" : "false",
                    get_chk(5) ? "true" : "false",
                    get_chk(6) ? "true" : "false",
                    get_chk(7) ? "true" : "false",
                    get_chk(8) ? "true" : "false",
                    proc_count);
            fclose(fp);
            rc_exit = 0;
        }
        DestroyWindow(hwnd);
        if (g_bg_brush) DeleteObject(g_bg_brush);
        if (g_font_norm) DeleteObject(g_font_norm);
        if (g_font_bold) DeleteObject(g_font_bold);
        if (g_font_title) DeleteObject(g_font_title);
        if (wargv) LocalFree(wargv);
        CoUninitialize();
        CloseHandle(instance_mutex);
        return rc_exit;
    }

    if (start_minimized) {
        if (add_tray_icon(hwnd)) {
            ShowWindow(hwnd, SW_HIDE);
        } else {
            ShowWindow(hwnd, nShow);
            UpdateWindow(hwnd);
        }
    } else {
        ShowWindow(hwnd, nShow);
        UpdateWindow(hwnd);
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (g_bg_brush) DeleteObject(g_bg_brush);
    if (g_font_norm) DeleteObject(g_font_norm);
    if (g_font_bold) DeleteObject(g_font_bold);
    if (g_font_title) DeleteObject(g_font_title);
    if (wargv) LocalFree(wargv);
    CoUninitialize();
    CloseHandle(instance_mutex);
    return (int)msg.wParam;
}
