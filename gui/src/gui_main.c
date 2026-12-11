#include "igo.h"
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
    IDC_BTN_APPLY
};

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

static uint32_t populate_processes(void) {
    if (!g_combo_proc) return 0;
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
    if (count > 0) SendMessageW(g_combo_proc, CB_SETCURSEL, 0, 0);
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
               L"RAM: %llu MB livre / %llu MB total   |   IGCL: %ls (v%u.%u, %u recursos 3D)   |   Exes GPUPref: %u",
               (unsigned long long)sys.ram_avail_mb, (unsigned long long)sys.ram_total_mb,
               igcl.available ? L"Ativo" : L"Indisponível",
               igcl.version_major, igcl.version_minor, igcl.supported_3d_features,
               reg.registered_exes);
    SetWindowTextW(g_lbl_ram_igcl, buf);

    _snwprintf(buf, 512, L"Segurança: %ls (100%% Intacta — nenhuma opção altera VBS/HVCI/Defender/Avast)   |   Admin: %ls",
               sys.hvci_enabled ? L"HVCI Ativo" : L"HVCI Inativo",
               sys.is_admin ? L"Sim" : L"Não");
    SetWindowTextW(g_lbl_security, buf);

    _snwprintf(buf, 512, L"Intel: %u arq (%.1f MB)  |  D3D: %u arq (%.1f MB)  |  Total: %.1f MB",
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
    make_ctrl(L"BUTTON", L" Diagnóstico do Sistema ", BS_GROUPBOX, 0, 14, 10, 872, 92, 0, g_font_bold);
    g_lbl_cpu_gpu = make_ctrl(L"STATIC", L"Carregando...", SS_LEFT | SS_NOPREFIX, 0, 28, 32, 844, 18, IDC_LBL_CPU_GPU, g_font_norm);
    g_lbl_ram_igcl = make_ctrl(L"STATIC", L"Carregando...", SS_LEFT | SS_NOPREFIX, 0, 28, 54, 844, 18, IDC_LBL_RAM_IGCL, g_font_norm);
    g_lbl_security = make_ctrl(L"STATIC", L"Carregando...", SS_LEFT | SS_NOPREFIX, 0, 28, 76, 844, 18, IDC_LBL_SECURITY, g_font_bold);

    /* Left Column: Selectable Optimizations */
    make_ctrl(L"BUTTON", L" Otimizações Selecionáveis (AC / Gaming) ", BS_GROUPBOX, 0, 14, 110, 446, 488, 0, g_font_bold);

    make_ctrl(L"STATIC", L"Energia (somente na tomada — bateria preservada):", SS_LEFT, 0, 28, 134, 418, 18, 0, g_font_bold);
    g_chk[0] = make_ctrl(L"BUTTON", L"Intel(R) Graphics Power Plan -> Desempenho Máximo", BS_AUTOCHECKBOX, 0, 28, 156, 418, 22, IDC_CHK_INTEL_GFX, g_font_norm);
    g_chk[1] = make_ctrl(L"BUTTON", L"PCI Express ASPM -> Desligado (menor latência NVMe)", BS_AUTOCHECKBOX, 0, 28, 180, 418, 22, IDC_CHK_ASPM, g_font_norm);

    make_ctrl(L"STATIC", L"DirectX, Shaders e Jogos:", SS_LEFT, 0, 28, 214, 418, 18, 0, g_font_bold);
    g_chk[2] = make_ctrl(L"BUTTON", L"Otimizações p/ Jogos em Janela (SwapEffectUpgradeEnable)", BS_AUTOCHECKBOX, 0, 28, 236, 418, 22, IDC_CHK_SWAP_EFFECT, g_font_norm);
    g_chk[3] = make_ctrl(L"BUTTON", L"Registrar jogos com Alto Desempenho (GpuPreference=2)", BS_AUTOCHECKBOX, 0, 28, 260, 418, 22, IDC_CHK_REG_EXES, g_font_norm);

    make_ctrl(L"STATIC", L"Pasta extra de jogos (opcional):", SS_LEFT, 0, 46, 286, 220, 16, 0, g_font_norm);
    g_edit_games_dir = make_ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_BORDER, 0, 46, 305, 312, 24, IDC_EDIT_GAMES_DIR, g_font_norm);
    make_ctrl(L"BUTTON", L"Procurar...", BS_PUSHBUTTON, 0, 364, 305, 82, 24, IDC_BTN_BROWSE_GAMES, g_font_norm);

    g_chk[4] = make_ctrl(L"BUTTON", L"Desativar Game DVR / Captura em 2º plano", BS_AUTOCHECKBOX, 0, 28, 340, 418, 22, IDC_CHK_GAME_DVR_OFF, g_font_norm);
    g_chk[5] = make_ctrl(L"BUTTON", L"Ativar Modo de Jogo (Game Mode)", BS_AUTOCHECKBOX, 0, 28, 364, 418, 22, IDC_CHK_GAME_MODE, g_font_norm);

    make_ctrl(L"STATIC", L"Sistema e Interface (Seguros):", SS_LEFT, 0, 28, 398, 418, 18, 0, g_font_bold);
    g_chk[6] = make_ctrl(L"BUTTON", L"Prioridade MMCSS p/ Jogos (High + SystemResponsiveness=10)", BS_AUTOCHECKBOX, 0, 28, 420, 418, 22, IDC_CHK_MMCSS, g_font_norm);
    g_chk[7] = make_ctrl(L"BUTTON", L"Reduzir carga do DWM (Transparência/Animações/Aero Peek Off)", BS_AUTOCHECKBOX, 0, 28, 444, 418, 22, IDC_CHK_DWM_LIGHT, g_font_norm);
    g_chk[8] = make_ctrl(L"BUTTON", L"Desativar apps UWP (Store) em 2º plano", BS_AUTOCHECKBOX, 0, 28, 468, 418, 22, IDC_CHK_UWP_BG_OFF, g_font_norm);

    make_ctrl(L"STATIC", L"Dica: no Dell Optimizer, use Gerenciamento Térmico em Ultra Performance ao jogar na tomada.",
              SS_LEFT, 0, 28, 504, 418, 36, 0, g_font_norm);

    /* Right Column: On-demand Gaming Tools + Log */
    make_ctrl(L"BUTTON", L" Cache de Shaders (Intel + D3D) ", BS_GROUPBOX, 0, 472, 110, 414, 86, 0, g_font_bold);
    g_lbl_shader_info = make_ctrl(L"STATIC", L"Carregando...", SS_LEFT | SS_NOPREFIX, 0, 486, 134, 386, 18, IDC_LBL_SHADER_INFO, g_font_norm);
    make_ctrl(L"BUTTON", L"Limpar Cache de Shaders", BS_PUSHBUTTON, 0, 486, 158, 180, 26, IDC_BTN_CLEAR_SHADERS, g_font_norm);

    make_ctrl(L"BUTTON", L" DXVK (DirectX 9/10/11 -> Vulkan) ", BS_GROUPBOX, 0, 472, 204, 414, 122, 0, g_font_bold);
    make_ctrl(L"STATIC", L"Pasta do executável do jogo:", SS_LEFT, 0, 486, 226, 250, 16, 0, g_font_norm);
    g_edit_dxvk_dir = make_ctrl(L"EDIT", L"", ES_AUTOHSCROLL | WS_BORDER, 0, 486, 245, 296, 24, IDC_EDIT_DXVK_DIR, g_font_norm);
    make_ctrl(L"BUTTON", L"Procurar...", BS_PUSHBUTTON, 0, 788, 245, 84, 24, IDC_BTN_BROWSE_DXVK, g_font_norm);
    make_ctrl(L"BUTTON", L"Instalar dxvk.conf", BS_PUSHBUTTON, 0, 486, 276, 150, 26, IDC_BTN_DEPLOY_DXVK, g_font_norm);
    g_lbl_dxvk_warn = make_ctrl(L"STATIC", L"Somente single-player/offline (nunca use com anti-cheat).",
                                SS_LEFT, 0, 644, 274, 228, 34, IDC_LBL_DXVK_WARN, g_font_norm);

    make_ctrl(L"BUTTON", L" Priorizar Processo do Jogo (P-cores) ", BS_GROUPBOX, 0, 472, 334, 414, 96, 0, g_font_bold);
    g_combo_proc = make_ctrl(L"COMBOBOX", L"", CBS_DROPDOWN | CBS_SORT | WS_VSCROLL, 0, 486, 358, 220, 200, IDC_COMBO_PROC, g_font_norm);
    make_ctrl(L"BUTTON", L"Atualizar", BS_PUSHBUTTON, 0, 712, 357, 74, 24, IDC_BTN_REFRESH_PROC, g_font_norm);
    make_ctrl(L"BUTTON", L"Aplicar Prioridade ALTA", BS_PUSHBUTTON, 0, 486, 390, 180, 26, IDC_BTN_BOOST_PROC, g_font_norm);

    make_ctrl(L"BUTTON", L" Log de Operações ", BS_GROUPBOX, 0, 472, 438, 414, 160, 0, g_font_bold);
    g_edit_log = make_ctrl(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL | WS_BORDER,
                           0, 486, 460, 386, 126, IDC_EDIT_LOG, g_font_norm);

    /* Bottom Action Bar */
    make_ctrl(L"BUTTON", L"Marcar Recomendadas", BS_PUSHBUTTON, 0, 14, 612, 165, 34, IDC_BTN_RECOMMENDED, g_font_norm);
    make_ctrl(L"BUTTON", L"Atualizar Diagnóstico", BS_PUSHBUTTON, 0, 189, 612, 160, 34, IDC_BTN_REFRESH, g_font_norm);
    make_ctrl(L"BUTTON", L"Restaurar Backup", BS_PUSHBUTTON, 0, 540, 612, 150, 34, IDC_BTN_RESTORE, g_font_norm);
    make_ctrl(L"BUTTON", L"Aplicar Selecionadas", BS_DEFPUSHBUTTON, 0, 700, 612, 186, 34, IDC_BTN_APPLY, g_font_bold);

    for (int i = 0; i < 9; i++) {
        if (!g_chk[i]) return false;
    }
    return g_lbl_cpu_gpu && g_lbl_ram_igcl && g_lbl_security && g_edit_games_dir &&
           g_edit_dxvk_dir && g_lbl_shader_info && g_combo_proc && g_edit_log;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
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
            switch (id) {
                case IDC_BTN_RECOMMENDED:
                    for (int i = 0; i < 9; i++) set_chk(i, true);
                    append_log(L"Todas as 9 otimizações recomendadas marcadas.");
                    break;

                case IDC_BTN_REFRESH:
                    refresh_diagnostics(NULL, NULL, NULL, NULL, NULL);
                    populate_processes();
                    append_log(L"Diagnóstico e lista de processos atualizados.");
                    break;

                case IDC_BTN_BROWSE_GAMES: {
                    wchar_t dir[MAX_PATH * 2];
                    if (browse_folder(hwnd, L"Selecione uma pasta adicional de jogos", dir, MAX_PATH * 2)) {
                        SetWindowTextW(g_edit_games_dir, dir);
                    }
                    break;
                }

                case IDC_BTN_BROWSE_DXVK: {
                    wchar_t dir[MAX_PATH * 2];
                    if (browse_folder(hwnd, L"Selecione a pasta do executável (.exe) do jogo", dir, MAX_PATH * 2)) {
                        SetWindowTextW(g_edit_dxvk_dir, dir);
                    }
                    break;
                }

                case IDC_BTN_CLEAR_SHADERS: {
                    int ans = MessageBoxW(hwnd,
                        L"Deseja limpar os arquivos de cache em Intel\\ShaderCache e D3DSCache?\n"
                        L"Arquivos atualmente em uso serão ignorados com segurança.",
                        L"Limpar Cache de Shaders", MB_YESNO | MB_ICONQUESTION);
                    if (ans == IDYES) {
                        igo_shader_clear_result_t res;
                        igo_status_t st = igo_shader_clear(false, &res);
                        if (st == IGO_OK) {
                            wchar_t msgbuf[256];
                            _snwprintf(msgbuf, 256, L"Cache limpo: %u arquivos removidos (%.2f MB), %u em uso ignorados.",
                                       res.removed_files, (double)res.freed_bytes / (1024.0 * 1024.0), res.skipped_files);
                            append_log(msgbuf);
                            refresh_diagnostics(NULL, NULL, NULL, NULL, NULL);
                        } else {
                            append_log(L"Erro ao limpar cache de shaders.");
                        }
                    }
                    break;
                }

                case IDC_BTN_DEPLOY_DXVK: {
                    wchar_t dir[MAX_PATH * 2] = {0};
                    GetWindowTextW(g_edit_dxvk_dir, dir, MAX_PATH * 2);
                    if (dir[0] == L'\0') {
                        MessageBoxW(hwnd, L"Informe ou selecione a pasta do executável do jogo.",
                                    L"DXVK", MB_OK | MB_ICONWARNING);
                        break;
                    }
                    igo_status_t st = igo_deploy_dxvk_conf(dir);
                    if (st == IGO_OK) {
                        append_log(L"dxvk.conf instalado com sucesso na pasta selecionada.");
                        MessageBoxW(hwnd, L"dxvk.conf gravado com sucesso!\nLembrete: use apenas em jogos offline/single-player.",
                                    L"DXVK", MB_OK | MB_ICONINFORMATION);
                    } else {
                        append_log(L"Falha ao gravar dxvk.conf na pasta informada.");
                        MessageBoxW(hwnd, L"Não foi possível gravar dxvk.conf na pasta informada.",
                                    L"DXVK", MB_OK | MB_ICONERROR);
                    }
                    break;
                }

                case IDC_BTN_REFRESH_PROC: {
                    uint32_t cnt = populate_processes();
                    wchar_t msgbuf[128];
                    _snwprintf(msgbuf, 128, L"Lista de processos atualizada (%u executáveis).", cnt);
                    append_log(msgbuf);
                    break;
                }

                case IDC_BTN_BOOST_PROC: {
                    wchar_t proc[256] = {0};
                    GetWindowTextW(g_combo_proc, proc, 256);
                    if (proc[0] == L'\0') {
                        MessageBoxW(hwnd, L"Selecione ou digite o nome do .exe ou PID.", L"Prioridade", MB_OK | MB_ICONWARNING);
                        break;
                    }
                    uint32_t cnt = 0;
                    igo_status_t st = igo_boost_process(proc, &cnt);
                    if (st == IGO_OK) {
                        wchar_t msgbuf[320];
                        _snwprintf(msgbuf, 320, L"Prioridade ALTA aplicada a %u processo(s) de %ls.", cnt, proc);
                        append_log(msgbuf);
                    } else {
                        append_log(L"Falha ao aplicar prioridade (processo não encontrado ou acesso negado).");
                        MessageBoxW(hwnd, L"Não foi possível alterar a prioridade desse processo.",
                                    L"Prioridade", MB_OK | MB_ICONWARNING);
                    }
                    break;
                }

                case IDC_BTN_RESTORE: {
                    int ans = MessageBoxW(hwnd,
                        L"Deseja restaurar as configurações originais salvas no backup (igo-backend-backup.ini)?",
                        L"Restaurar Backup", MB_YESNO | MB_ICONQUESTION);
                    if (ans == IDYES) {
                        wchar_t bk[MAX_PATH * 2];
                        get_default_backup_path(bk, MAX_PATH * 2);
                        igo_status_t st = igo_backup_restore(bk);
                        if (st == IGO_OK) {
                            append_log(L"Backup restaurado com sucesso.");
                            refresh_diagnostics(NULL, NULL, NULL, NULL, NULL);
                            MessageBoxW(hwnd, L"Configurações originais restauradas.", L"Restaurar", MB_OK | MB_ICONINFORMATION);
                        } else if (st == IGO_ERR_NOT_FOUND) {
                            append_log(L"Backup ainda não existe (nenhuma alteração foi gravada por este app).");
                            MessageBoxW(hwnd, L"Arquivo igo-backend-backup.ini não encontrado ainda.",
                                        L"Restaurar", MB_OK | MB_ICONINFORMATION);
                        } else {
                            append_log(L"Erro ao restaurar backup.");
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
                        append_log(L"Erro ao criar backup antes de aplicar.");
                        MessageBoxW(hwnd, L"Falha ao criar backup de segurança.", L"Erro", MB_OK | MB_ICONERROR);
                        break;
                    }
                    if (bk_created) append_log(L"Backup inicial salvo em igo-backend-backup.ini.");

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
                        _snwprintf(msgbuf, 256, L"Otimizações aplicadas! (%u jogos registrados com Alto Desempenho).", exes);
                        append_log(msgbuf);
                        refresh_diagnostics(NULL, NULL, NULL, NULL, NULL);
                        MessageBoxW(hwnd, msgbuf, L"Intel Graphics Optimizer", MB_OK | MB_ICONINFORMATION);
                    } else {
                        append_log(L"Erro ao aplicar otimizações (verifique privilégios de Administrador).");
                        MessageBoxW(hwnd, L"Falha ao aplicar otimizações.", L"Erro", MB_OK | MB_ICONERROR);
                    }
                    break;
                }
            }
            break;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev;
    (void)lpCmd;

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);

    int wargc = 0;
    wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    const wchar_t *verify_json_path = NULL;
    if (wargv && wargc >= 3 && wcscmp(wargv[1], L"--verify-ui") == 0) {
        verify_json_path = wargv[2];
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
        return 1;
    }

    igo_sysinfo_t sys;
    igo_igcl_info_t igcl;
    igo_power_state_t pwr;
    igo_reg_state_t reg;
    igo_shader_stats_t sh;
    refresh_diagnostics(&sys, &igcl, &pwr, &reg, &sh);
    uint32_t proc_count = populate_processes();
    append_log(L"Pronto. Selecione as otimizações desejadas e clique em Aplicar Selecionadas.");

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
        return rc_exit;
    }

    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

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
    return (int)msg.wParam;
}
