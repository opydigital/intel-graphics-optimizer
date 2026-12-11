#include "igo.h"
#include <shlobj.h>
#include <stdio.h>
#include <string.h>

/* {A520A1A4-1780-4FF6-BD18-167343C5AF16} */
static const GUID IGO_FOLDERID_LocalAppDataLow = {
    0xA520A1A4, 0x1780, 0x4FF6, {0xBD, 0x18, 0x16, 0x73, 0x43, 0xC5, 0xAF, 0x16}
};
/* {F1B32785-6FBA-4FCF-9D55-7B8E7F157091} */
static const GUID IGO_FOLDERID_LocalAppData = {
    0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}
};

static bool get_shader_dirs(wchar_t *intel_dir, size_t intel_cap, wchar_t *d3d_dir, size_t d3d_cap) {
    PWSTR low_path = NULL;
    PWSTR local_path = NULL;
    bool ok = true;

    if (SUCCEEDED(SHGetKnownFolderPath(&IGO_FOLDERID_LocalAppDataLow, 0, NULL, &low_path)) && low_path) {
        _snwprintf(intel_dir, intel_cap, L"%ls\\Intel\\ShaderCache", low_path);
        CoTaskMemFree(low_path);
    } else {
        intel_dir[0] = L'\0';
        ok = false;
    }

    if (SUCCEEDED(SHGetKnownFolderPath(&IGO_FOLDERID_LocalAppData, 0, NULL, &local_path)) && local_path) {
        _snwprintf(d3d_dir, d3d_cap, L"%ls\\D3DSCache", local_path);
        CoTaskMemFree(local_path);
    } else {
        d3d_dir[0] = L'\0';
        ok = false;
    }

    return ok;
}

static void walk_cache_dir(const wchar_t *dir, bool do_delete, bool dry_run,
                           uint32_t *out_files, uint64_t *out_bytes, uint32_t *out_skipped) {
    if (!dir || !*dir) return;
    wchar_t pattern[MAX_PATH * 2];
    int n = _snwprintf(pattern, sizeof(pattern) / sizeof(pattern[0]), L"%ls\\*", dir);
    if (n <= 0 || n >= (int)(sizeof(pattern) / sizeof(pattern[0]))) return;

    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        wchar_t full[MAX_PATH * 2];
        int fn = _snwprintf(full, sizeof(full) / sizeof(full[0]), L"%ls\\%ls", dir, fd.cFileName);
        if (fn <= 0 || fn >= (int)(sizeof(full) / sizeof(full[0]))) continue;

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                walk_cache_dir(full, do_delete, dry_run, out_files, out_bytes, out_skipped);
            }
        } else {
            uint64_t sz = ((uint64_t)fd.nFileSizeHigh << 32) | (uint64_t)fd.nFileSizeLow;
            if (!do_delete || dry_run) {
                (*out_files)++;
                (*out_bytes) += sz;
            } else {
                if (DeleteFileW(full)) {
                    (*out_files)++;
                    (*out_bytes) += sz;
                } else if (out_skipped) {
                    (*out_skipped)++;
                }
            }
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

igo_status_t igo_shader_get_stats(igo_shader_stats_t *out) {
    if (!out) return IGO_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    wchar_t intel_dir[MAX_PATH * 2], d3d_dir[MAX_PATH * 2];
    get_shader_dirs(intel_dir, MAX_PATH * 2, d3d_dir, MAX_PATH * 2);

    walk_cache_dir(intel_dir, false, true, &out->intel_files, &out->intel_bytes, NULL);
    walk_cache_dir(d3d_dir, false, true, &out->d3d_files, &out->d3d_bytes, NULL);
    return IGO_OK;
}

igo_status_t igo_shader_clear(bool dry_run, igo_shader_clear_result_t *out) {
    if (!out) return IGO_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    wchar_t intel_dir[MAX_PATH * 2], d3d_dir[MAX_PATH * 2];
    get_shader_dirs(intel_dir, MAX_PATH * 2, d3d_dir, MAX_PATH * 2);

    walk_cache_dir(intel_dir, true, dry_run, &out->removed_files, &out->freed_bytes, &out->skipped_files);
    walk_cache_dir(d3d_dir, true, dry_run, &out->removed_files, &out->freed_bytes, &out->skipped_files);
    return IGO_OK;
}

igo_status_t igo_deploy_dxvk_conf(const wchar_t *target_dir) {
    if (!target_dir || !*target_dir) return IGO_ERR_INVALID_ARG;

    DWORD attr = GetFileAttributesW(target_dir);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        if (!CreateDirectoryW(target_dir, NULL)) {
            DWORD err = GetLastError();
            if (err == ERROR_ACCESS_DENIED) return IGO_ERR_ACCESS_DENIED;
            return IGO_ERR_IO;
        }
    } else if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return IGO_ERR_INVALID_ARG;
    }

    wchar_t conf_path[MAX_PATH * 2];
    int n = _snwprintf(conf_path, sizeof(conf_path) / sizeof(conf_path[0]), L"%ls\\dxvk.conf", target_dir);
    if (n <= 0 || n >= (int)(sizeof(conf_path) / sizeof(conf_path[0]))) return IGO_ERR_INVALID_ARG;

    FILE *fp = _wfopen(conf_path, L"wb");
    if (!fp) return IGO_ERR_IO;

    static const char DXVK_TEMPLATE[] =
        "# ==============================================================================\n"
        "# Template dxvk.conf otimizado para Intel UHD Graphics (Alder Lake, 64 EUs)\n"
        "# CPU: Intel Core i3-1215U (2P + 4E) | RAM: 16 GB @ 2667 MHz (UMA compartilhada)\n"
        "# ==============================================================================\n"
        "# AVISO: Use APENAS em jogos single-player / offline (nunca com anti-cheat).\n"
        "# ==============================================================================\n\n"
        "dxvk.gplAsyncCache = True\n"
        "dxgi.emulateUMA = True\n"
        "dxgi.maxFrameLatency = 1\n"
        "d3d9.maxFrameLatency = 1\n"
        "d3d9.samplerAnisotropy = 4\n"
        "d3d11.disableMsaa = True\n";

    size_t len = strlen(DXVK_TEMPLATE);
    size_t written = fwrite(DXVK_TEMPLATE, 1, len, fp);
    fclose(fp);

    return (written == len) ? IGO_OK : IGO_ERR_IO;
}
