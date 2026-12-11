#include "igo.h"
#include <string.h>

static const wchar_t *REG_USER_GPU = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
static const wchar_t *REG_GAME_CFG = L"System\\GameConfigStore";
static const wchar_t *REG_GAME_DVR = L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR";
static const wchar_t *REG_GAME_BAR = L"Software\\Microsoft\\GameBar";
static const wchar_t *REG_MMCSS_PROFILE = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile";
static const wchar_t *REG_MMCSS_GAMES = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games";
static const wchar_t *REG_PERSONALIZE = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
static const wchar_t *REG_ADV = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
static const wchar_t *REG_DWM = L"Software\\Microsoft\\Windows\\DWM";
static const wchar_t *REG_BG_APPS = L"Software\\Microsoft\\Windows\\CurrentVersion\\BackgroundAccessApplications";

static igo_status_t lstatus_to_igo(LSTATUS st) {
    if (st == ERROR_SUCCESS) return IGO_OK;
    if (st == ERROR_ACCESS_DENIED) return IGO_ERR_ACCESS_DENIED;
    if (st == ERROR_FILE_NOT_FOUND) return IGO_ERR_NOT_FOUND;
    return IGO_ERR_WIN32;
}

static bool reg_get_dword(HKEY root, const wchar_t *subkey, const wchar_t *name, DWORD *out) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) return false;
    DWORD val = 0, cb = sizeof(val), type = 0;
    LSTATUS st = RegQueryValueExW(hKey, name, NULL, &type, (LPBYTE)&val, &cb);
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS || type != REG_DWORD) return false;
    *out = val;
    return true;
}

static bool reg_get_sz(HKEY root, const wchar_t *subkey, const wchar_t *name, wchar_t *out, size_t cap_chars) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) return false;
    DWORD cb = (DWORD)(cap_chars * sizeof(wchar_t)), type = 0;
    LSTATUS st = RegQueryValueExW(hKey, name, NULL, &type, (LPBYTE)out, &cb);
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return false;
    out[cap_chars - 1] = L'\0';
    return true;
}

static igo_status_t reg_set_dword(HKEY root, const wchar_t *subkey, const wchar_t *name, DWORD val) {
    HKEY hKey = NULL;
    LSTATUS st = RegCreateKeyExW(root, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                                 KEY_SET_VALUE | KEY_WOW64_64KEY, NULL, &hKey, NULL);
    if (st != ERROR_SUCCESS) return lstatus_to_igo(st);
    st = RegSetValueExW(hKey, name, 0, REG_DWORD, (const BYTE *)&val, sizeof(val));
    RegCloseKey(hKey);
    return lstatus_to_igo(st);
}

static igo_status_t reg_set_sz(HKEY root, const wchar_t *subkey, const wchar_t *name, const wchar_t *val) {
    HKEY hKey = NULL;
    LSTATUS st = RegCreateKeyExW(root, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                                 KEY_SET_VALUE | KEY_WOW64_64KEY, NULL, &hKey, NULL);
    if (st != ERROR_SUCCESS) return lstatus_to_igo(st);
    DWORD cb = (DWORD)((wcslen(val) + 1) * sizeof(wchar_t));
    st = RegSetValueExW(hKey, name, 0, REG_SZ, (const BYTE *)val, cb);
    RegCloseKey(hKey);
    return lstatus_to_igo(st);
}

static bool starts_with_ci(const wchar_t *str, const wchar_t *prefix) {
    size_t n = wcslen(prefix);
    return _wcsnicmp(str, prefix, n) == 0;
}

static bool should_ignore_exe(const wchar_t *name) {
    return starts_with_ci(name, L"unins") ||
           starts_with_ci(name, L"crash") ||
           starts_with_ci(name, L"unitycrashhandler") ||
           starts_with_ci(name, L"redist") ||
           starts_with_ci(name, L"dxsetup") ||
           starts_with_ci(name, L"vcredist");
}

static igo_status_t scan_and_register_exes(const wchar_t *dir, bool dry_run, uint32_t *io_count) {
    wchar_t pattern[MAX_PATH * 2];
    int n = _snwprintf(pattern, sizeof(pattern) / sizeof(pattern[0]), L"%ls\\*", dir);
    if (n <= 0 || n >= (int)(sizeof(pattern) / sizeof(pattern[0]))) return IGO_OK;

    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return IGO_OK;

    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;

        wchar_t full[MAX_PATH * 2];
        int fn = _snwprintf(full, sizeof(full) / sizeof(full[0]), L"%ls\\%ls", dir, fd.cFileName);
        if (fn <= 0 || fn >= (int)(sizeof(full) / sizeof(full[0]))) continue;

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                igo_status_t st = scan_and_register_exes(full, dry_run, io_count);
                if (st != IGO_OK) {
                    FindClose(hFind);
                    return st;
                }
            }
        } else {
            size_t len = wcslen(fd.cFileName);
            if (len > 4 && _wcsicmp(fd.cFileName + len - 4, L".exe") == 0 && !should_ignore_exe(fd.cFileName)) {
                if (!dry_run) {
                    igo_status_t st = reg_set_sz(HKEY_CURRENT_USER, REG_USER_GPU, full, L"GpuPreference=2;");
                    if (st != IGO_OK) {
                        FindClose(hFind);
                        return st;
                    }
                }
                (*io_count)++;
            }
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
    return IGO_OK;
}

igo_status_t igo_reg_read_state(igo_reg_state_t *out) {
    if (!out) return IGO_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    wchar_t wbuf[512];
    if (reg_get_sz(HKEY_CURRENT_USER, REG_USER_GPU, L"DirectXUserGlobalSettings", wbuf, 512)) {
        out->swap_effect_upgrade = (wcsstr(wbuf, L"SwapEffectUpgradeEnable=1") != NULL);
    }

    HKEY hGpu = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_USER_GPU, 0, KEY_READ | KEY_WOW64_64KEY, &hGpu) == ERROR_SUCCESS) {
        DWORD idx = 0;
        wchar_t val_name[MAX_PATH * 2];
        for (;;) {
            DWORD cch = (DWORD)(sizeof(val_name) / sizeof(val_name[0]));
            LSTATUS st = RegEnumValueW(hGpu, idx++, val_name, &cch, NULL, NULL, NULL, NULL);
            if (st == ERROR_NO_MORE_ITEMS) break;
            if (st == ERROR_SUCCESS && _wcsicmp(val_name, L"DirectXUserGlobalSettings") != 0) {
                out->registered_exes++;
            }
        }
        RegCloseKey(hGpu);
    }

    DWORD dw = 0;
    if (reg_get_dword(HKEY_CURRENT_USER, REG_GAME_CFG, L"GameDVR_Enabled", &dw)) {
        out->game_dvr_enabled = (dw != 0);
    } else {
        out->game_dvr_enabled = true;
    }
    if (reg_get_dword(HKEY_CURRENT_USER, REG_GAME_DVR, L"AppCaptureEnabled", &dw)) {
        out->app_capture_enabled = (dw != 0);
    }
    if (reg_get_dword(HKEY_CURRENT_USER, REG_GAME_BAR, L"AllowAutoGameMode", &dw)) {
        out->allow_auto_game_mode = (dw != 0);
    }
    if (reg_get_dword(HKEY_CURRENT_USER, REG_GAME_BAR, L"AutoGameModeEnabled", &dw)) {
        out->auto_game_mode_enabled = (dw != 0);
    }

    if (reg_get_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"GPU Priority", &dw)) {
        out->mmcss_gpu_priority = dw;
    }
    if (reg_get_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"Priority", &dw)) {
        out->mmcss_priority = dw;
    }
    if (reg_get_sz(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"Scheduling Category", wbuf, 64)) {
        igo_wide_to_utf8(wbuf, out->mmcss_scheduling, sizeof(out->mmcss_scheduling));
    }
    if (reg_get_sz(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"SFIO Priority", wbuf, 64)) {
        igo_wide_to_utf8(wbuf, out->mmcss_sfio, sizeof(out->mmcss_sfio));
    }
    if (reg_get_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_PROFILE, L"SystemResponsiveness", &dw)) {
        out->system_responsiveness = dw;
    }

    if (reg_get_dword(HKEY_CURRENT_USER, REG_PERSONALIZE, L"EnableTransparency", &dw)) {
        out->enable_transparency = (dw != 0);
    } else {
        out->enable_transparency = true;
    }
    if (reg_get_dword(HKEY_CURRENT_USER, REG_ADV, L"TaskbarAnimations", &dw)) {
        out->taskbar_animations = (dw != 0);
    } else {
        out->taskbar_animations = true;
    }
    if (reg_get_dword(HKEY_CURRENT_USER, REG_DWM, L"EnableAeroPeek", &dw)) {
        out->enable_aero_peek = (dw != 0);
    } else {
        out->enable_aero_peek = true;
    }
    if (reg_get_dword(HKEY_CURRENT_USER, REG_BG_APPS, L"GlobalUserDisabled", &dw)) {
        out->uwp_bg_disabled = (dw != 0);
    }

    return IGO_OK;
}

igo_status_t igo_reg_apply_options(const igo_options_t *opts, const wchar_t *const *game_dirs,
                                   size_t dir_count, bool dry_run, uint32_t *out_exes) {
    if (!opts || !out_exes) return IGO_ERR_INVALID_ARG;
    *out_exes = 0;

    if (!dry_run) {
        wchar_t existing[512] = {0};
        wchar_t next[512] = {0};
        const wchar_t *target_flag = opts->swap_effect_upgrade
            ? L"SwapEffectUpgradeEnable=1"
            : L"SwapEffectUpgradeEnable=0";

        if (reg_get_sz(HKEY_CURRENT_USER, REG_USER_GPU, L"DirectXUserGlobalSettings", existing, 450) &&
            existing[0] != L'\0') {
            wcsncpy(next, existing, 511);
            next[511] = L'\0';
            wchar_t *p = wcsstr(next, L"SwapEffectUpgradeEnable=");
            if (p && (p[24] == L'0' || p[24] == L'1')) {
                p[24] = opts->swap_effect_upgrade ? L'1' : L'0';
            } else {
                size_t elen = wcslen(existing);
                const wchar_t *sep = (existing[elen - 1] == L';') ? L"" : L";";
                _snwprintf(next, 512, L"%ls%ls%ls;", existing, sep, target_flag);
            }
        } else {
            _snwprintf(next, 512, L"%ls;", target_flag);
        }
        igo_status_t st = reg_set_sz(HKEY_CURRENT_USER, REG_USER_GPU, L"DirectXUserGlobalSettings", next);
        if (st != IGO_OK) return st;
    }

    if (opts->register_game_exes) {
        for (size_t i = 0; i < dir_count; i++) {
            if (game_dirs[i] && game_dirs[i][0] != L'\0') {
                igo_status_t st = scan_and_register_exes(game_dirs[i], dry_run, out_exes);
                if (st != IGO_OK) return st;
            }
        }
    }

    if (dry_run) {
        return IGO_OK;
    }

    igo_status_t st;
    DWORD dvr_val = opts->disable_game_dvr ? 0u : 1u;
    if ((st = reg_set_dword(HKEY_CURRENT_USER, REG_GAME_CFG, L"GameDVR_Enabled", dvr_val)) != IGO_OK) return st;
    if ((st = reg_set_dword(HKEY_CURRENT_USER, REG_GAME_DVR, L"AppCaptureEnabled", dvr_val)) != IGO_OK) return st;

    DWORD gm_val = opts->enable_game_mode ? 1u : 0u;
    if ((st = reg_set_dword(HKEY_CURRENT_USER, REG_GAME_BAR, L"AllowAutoGameMode", gm_val)) != IGO_OK) return st;
    if ((st = reg_set_dword(HKEY_CURRENT_USER, REG_GAME_BAR, L"AutoGameModeEnabled", gm_val)) != IGO_OK) return st;

    if (opts->mmcss_gaming) {
        if ((st = reg_set_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"GPU Priority", 8)) != IGO_OK) return st;
        if ((st = reg_set_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"Priority", 6)) != IGO_OK) return st;
        if ((st = reg_set_sz(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"Scheduling Category", L"High")) != IGO_OK) return st;
        if ((st = reg_set_sz(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"SFIO Priority", L"High")) != IGO_OK) return st;
        if ((st = reg_set_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_PROFILE, L"SystemResponsiveness", 10)) != IGO_OK) return st;
    } else {
        if ((st = reg_set_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"GPU Priority", 8)) != IGO_OK) return st;
        if ((st = reg_set_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"Priority", 2)) != IGO_OK) return st;
        if ((st = reg_set_sz(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"Scheduling Category", L"Medium")) != IGO_OK) return st;
        if ((st = reg_set_sz(HKEY_LOCAL_MACHINE, REG_MMCSS_GAMES, L"SFIO Priority", L"Normal")) != IGO_OK) return st;
        if ((st = reg_set_dword(HKEY_LOCAL_MACHINE, REG_MMCSS_PROFILE, L"SystemResponsiveness", 20)) != IGO_OK) return st;
    }

    DWORD dwm_val = opts->dwm_lightweight ? 0u : 1u;
    if ((st = reg_set_dword(HKEY_CURRENT_USER, REG_PERSONALIZE, L"EnableTransparency", dwm_val)) != IGO_OK) return st;
    if ((st = reg_set_dword(HKEY_CURRENT_USER, REG_ADV, L"TaskbarAnimations", dwm_val)) != IGO_OK) return st;
    if ((st = reg_set_dword(HKEY_CURRENT_USER, REG_DWM, L"EnableAeroPeek", dwm_val)) != IGO_OK) return st;

    DWORD uwp_val = opts->disable_uwp_bg ? 1u : 0u;
    if ((st = reg_set_dword(HKEY_CURRENT_USER, REG_BG_APPS, L"GlobalUserDisabled", uwp_val)) != IGO_OK) return st;

    return IGO_OK;
}

igo_status_t igo_reg_apply_all(const wchar_t *const *game_dirs, size_t dir_count,
                               bool dry_run, uint32_t *out_exes) {
    igo_options_t all = {true, true, true, true, true, true, true, true, true};
    return igo_reg_apply_options(&all, game_dirs, dir_count, dry_run, out_exes);
}

igo_status_t igo_apply_options(const igo_options_t *opts, const wchar_t *const *game_dirs,
                               size_t dir_count, bool dry_run, uint32_t *out_exes) {
    if (!opts || !out_exes) return IGO_ERR_INVALID_ARG;
    if (!dry_run) {
        igo_status_t st = igo_power_apply_options(opts->intel_gfx_max_perf, opts->pcie_aspm_off);
        if (st != IGO_OK) return st;
    }
    return igo_reg_apply_options(opts, game_dirs, dir_count, dry_run, out_exes);
}
