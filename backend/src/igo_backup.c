#include "igo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct reg_item_desc_s {
    const char *id;
    HKEY root;
    const wchar_t *subkey;
    const wchar_t *name;
    DWORD type; /* REG_DWORD or REG_SZ */
} reg_item_desc_t;

static const reg_item_desc_t BACKUP_ITEMS[] = {
    {"GameDVR_Enabled", HKEY_CURRENT_USER, L"System\\GameConfigStore", L"GameDVR_Enabled", REG_DWORD},
    {"AppCaptureEnabled", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"AppCaptureEnabled", REG_DWORD},
    {"AllowAutoGameMode", HKEY_CURRENT_USER, L"Software\\Microsoft\\GameBar", L"AllowAutoGameMode", REG_DWORD},
    {"AutoGameModeEnabled", HKEY_CURRENT_USER, L"Software\\Microsoft\\GameBar", L"AutoGameModeEnabled", REG_DWORD},
    {"MmcssGpuPriority", HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games", L"GPU Priority", REG_DWORD},
    {"MmcssPriority", HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games", L"Priority", REG_DWORD},
    {"MmcssScheduling", HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games", L"Scheduling Category", REG_SZ},
    {"MmcssSfio", HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile\\Tasks\\Games", L"SFIO Priority", REG_SZ},
    {"SystemResponsiveness", HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile", L"SystemResponsiveness", REG_DWORD},
    {"EnableTransparency", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"EnableTransparency", REG_DWORD},
    {"TaskbarAnimations", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"TaskbarAnimations", REG_DWORD},
    {"EnableAeroPeek", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"EnableAeroPeek", REG_DWORD},
    {"GlobalUserDisabled", HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\BackgroundAccessApplications", L"GlobalUserDisabled", REG_DWORD},
    {"DirectXUserGlobalSettings", HKEY_CURRENT_USER, L"Software\\Microsoft\\DirectX\\UserGpuPreferences", L"DirectXUserGlobalSettings", REG_SZ}
};

static bool file_exists_w(const wchar_t *path) {
    DWORD attr = GetFileAttributesW(path);
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

static bool query_reg_item(const reg_item_desc_t *d, bool *out_exists, char *out_val, size_t out_cap) {
    HKEY hKey = NULL;
    *out_exists = false;
    out_val[0] = '\0';
    if (RegOpenKeyExW(d->root, d->subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
        return true;
    }
    if (d->type == REG_DWORD) {
        DWORD dw = 0, cb = sizeof(dw), t = 0;
        if (RegQueryValueExW(hKey, d->name, NULL, &t, (LPBYTE)&dw, &cb) == ERROR_SUCCESS && t == REG_DWORD) {
            *out_exists = true;
            snprintf(out_val, out_cap, "%lu", (unsigned long)dw);
        }
    } else {
        wchar_t wbuf[512];
        DWORD cb = sizeof(wbuf), t = 0;
        if (RegQueryValueExW(hKey, d->name, NULL, &t, (LPBYTE)wbuf, &cb) == ERROR_SUCCESS &&
            (t == REG_SZ || t == REG_EXPAND_SZ)) {
            wbuf[511] = L'\0';
            *out_exists = true;
            igo_wide_to_utf8(wbuf, out_val, out_cap);
        }
    }
    RegCloseKey(hKey);
    return true;
}

igo_status_t igo_backup_create_if_missing(const wchar_t *backup_path, bool *out_created) {
    if (!backup_path || !out_created) return IGO_ERR_INVALID_ARG;
    *out_created = false;
    if (file_exists_w(backup_path)) {
        return IGO_OK;
    }

    igo_power_state_t pwr;
    igo_status_t st = igo_power_read(&pwr);
    if (st != IGO_OK) return st;

    FILE *fp = _wfopen(backup_path, L"wb");
    if (!fp) return IGO_ERR_IO;

    fprintf(fp, "# Intel Graphics Optimizer C Backend Backup\n");
    fprintf(fp, "Power.IntelGfxAC=%u\n", pwr.intel_gfx_ac);
    fprintf(fp, "Power.PcieAspmAC=%u\n", pwr.pcie_aspm_ac);

    size_t count = sizeof(BACKUP_ITEMS) / sizeof(BACKUP_ITEMS[0]);
    for (size_t i = 0; i < count; i++) {
        bool exists = false;
        char val[1024];
        query_reg_item(&BACKUP_ITEMS[i], &exists, val, sizeof(val));
        fprintf(fp, "Reg.%s.Exists=%d\n", BACKUP_ITEMS[i].id, exists ? 1 : 0);
        if (exists) {
            fprintf(fp, "Reg.%s.Value=%s\n", BACKUP_ITEMS[i].id, val);
        }
    }

    fclose(fp);
    *out_created = true;
    return IGO_OK;
}

static igo_status_t apply_restored_item(const reg_item_desc_t *d, bool exists, const char *val) {
    if (!exists) {
        HKEY hKey = NULL;
        LSTATUS st = RegOpenKeyExW(d->root, d->subkey, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hKey);
        if (st == ERROR_FILE_NOT_FOUND) return IGO_OK;
        if (st != ERROR_SUCCESS) return (st == ERROR_ACCESS_DENIED) ? IGO_ERR_ACCESS_DENIED : IGO_ERR_WIN32;
        st = RegDeleteValueW(hKey, d->name);
        RegCloseKey(hKey);
        if (st == ERROR_FILE_NOT_FOUND || st == ERROR_SUCCESS) return IGO_OK;
        return (st == ERROR_ACCESS_DENIED) ? IGO_ERR_ACCESS_DENIED : IGO_ERR_WIN32;
    }

    HKEY hKey = NULL;
    LSTATUS st = RegCreateKeyExW(d->root, d->subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                                 KEY_SET_VALUE | KEY_WOW64_64KEY, NULL, &hKey, NULL);
    if (st != ERROR_SUCCESS) return (st == ERROR_ACCESS_DENIED) ? IGO_ERR_ACCESS_DENIED : IGO_ERR_WIN32;

    if (d->type == REG_DWORD) {
        DWORD dw = (DWORD)strtoul(val, NULL, 10);
        st = RegSetValueExW(hKey, d->name, 0, REG_DWORD, (const BYTE *)&dw, sizeof(dw));
    } else {
        wchar_t wval[512];
        MultiByteToWideChar(CP_UTF8, 0, val, -1, wval, 512);
        wval[511] = L'\0';
        DWORD cb = (DWORD)((wcslen(wval) + 1) * sizeof(wchar_t));
        st = RegSetValueExW(hKey, d->name, 0, REG_SZ, (const BYTE *)wval, cb);
    }
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS) return (st == ERROR_ACCESS_DENIED) ? IGO_ERR_ACCESS_DENIED : IGO_ERR_WIN32;
    return IGO_OK;
}

igo_status_t igo_backup_restore(const wchar_t *backup_path) {
    if (!backup_path) return IGO_ERR_INVALID_ARG;
    if (!file_exists_w(backup_path)) return IGO_ERR_NOT_FOUND;

    FILE *fp = _wfopen(backup_path, L"rb");
    if (!fp) return IGO_ERR_IO;

    size_t count = sizeof(BACKUP_ITEMS) / sizeof(BACKUP_ITEMS[0]);
    bool *item_exists = (bool *)calloc(count, sizeof(bool));
    bool *item_seen = (bool *)calloc(count, sizeof(bool));
    char (*item_vals)[512] = calloc(count, sizeof(*item_vals));
    if (!item_exists || !item_seen || !item_vals) {
        free(item_exists);
        free(item_seen);
        free(item_vals);
        fclose(fp);
        return IGO_ERR_IO;
    }

    uint32_t intel_ac = 1;
    uint32_t aspm_ac = 1;
    char line[1536];

    while (fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (line[0] == '\0' || line[0] == '#') continue;

        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line;
        const char *v = eq + 1;

        if (strcmp(k, "Power.IntelGfxAC") == 0) {
            intel_ac = (uint32_t)strtoul(v, NULL, 10);
        } else if (strcmp(k, "Power.PcieAspmAC") == 0) {
            aspm_ac = (uint32_t)strtoul(v, NULL, 10);
        } else if (strncmp(k, "Reg.", 4) == 0) {
            const char *rest = k + 4;
            for (size_t i = 0; i < count; i++) {
                size_t idlen = strlen(BACKUP_ITEMS[i].id);
                if (strncmp(rest, BACKUP_ITEMS[i].id, idlen) == 0) {
                    if (strcmp(rest + idlen, ".Exists") == 0) {
                        item_exists[i] = (atoi(v) != 0);
                        item_seen[i] = true;
                    } else if (strcmp(rest + idlen, ".Value") == 0) {
                        snprintf(item_vals[i], sizeof(item_vals[i]), "%s", v);
                    }
                    break;
                }
            }
        }
    }
    fclose(fp);

    igo_status_t st = igo_power_apply_ac(intel_ac, aspm_ac);
    if (st == IGO_OK) {
        for (size_t i = 0; i < count; i++) {
            if (item_seen[i]) {
                st = apply_restored_item(&BACKUP_ITEMS[i], item_exists[i], item_vals[i]);
                if (st != IGO_OK) break;
            }
        }
    }

    free(item_exists);
    free(item_seen);
    free(item_vals);
    return st;
}
