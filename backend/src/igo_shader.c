#include "igo.h"
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winhttp.h>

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
        "# Intel UHD Graphics DXVK configuration template\n"
        "# ==============================================================================\n"
        "# WARNING: Use only with offline or single-player games (never with anti-cheat).\n"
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

static bool dxvk_latest_version(char *version, size_t version_cap) {
    HINTERNET session = WinHttpOpen(L"IntelGraphicsOptimizer/1.0",
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    if (!WinHttpSetTimeouts(session, 10000, 10000, 10000, 30000)) {
        WinHttpCloseHandle(session);
        return false;
    }

    HINTERNET connection = WinHttpConnect(session, L"api.github.com",
                                          INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(
        connection, L"GET", L"/repos/doitsujin/dxvk/releases/latest", NULL,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    bool ok = false;
    char *response = NULL;

    if (request &&
        WinHttpAddRequestHeaders(request, L"Accept: application/vnd.github+json\r\n",
                                 (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD) &&
        WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, NULL)) {
        DWORD status = 0;
        DWORD status_size = sizeof(status);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                                WINHTTP_NO_HEADER_INDEX) && status == HTTP_STATUS_OK) {
            size_t used = 0;
            response = (char *)malloc(65536);
            if (response) {
                for (;;) {
                    DWORD available = 0;
                    if (!WinHttpQueryDataAvailable(request, &available)) break;
                    if (!available) {
                        response[used] = '\0';
                        char *tag = strstr(response, "\"tag_name\"");
                        if (tag && (tag = strchr(tag, ':')) != NULL) {
                            tag++;
                            while (*tag == ' ' || *tag == '\t' || *tag == '\r' || *tag == '\n') tag++;
                            if (*tag++ == '"') {
                                char *end = strchr(tag, '"');
                                if (end && end > tag && (size_t)(end - tag) < version_cap) {
                                    size_t len = (size_t)(end - tag);
                                    bool valid = tag[0] == 'v' && len > 1;
                                    for (size_t i = 1; valid && i < len; i++) {
                                        if (!((tag[i] >= '0' && tag[i] <= '9') || tag[i] == '.')) valid = false;
                                    }
                                    if (valid) {
                                        memcpy(version, tag, len);
                                        version[len] = '\0';
                                        ok = true;
                                    }
                                }
                            }
                        }
                        break;
                    }
                    if (used + available >= 65536) break;
                    DWORD read = 0;
                    if (!WinHttpReadData(request, response + used, available, &read)) break;
                    used += read;
                }
            }
        }
    }

    free(response);
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return ok;
}

static bool dxvk_http_download(const wchar_t *host, const wchar_t *path, const wchar_t *destination) {
    HINTERNET session = WinHttpOpen(L"IntelGraphicsOptimizer/1.0",
                                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    if (!WinHttpSetTimeouts(session, 10000, 10000, 10000, 30000)) {
        WinHttpCloseHandle(session);
        return false;
    }

    HINTERNET connection = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(
        connection, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        WINHTTP_FLAG_SECURE) : NULL;
    FILE *file = NULL;
    bool ok = false;

    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                      WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, NULL)) {
        DWORD status = 0;
        DWORD status_size = sizeof(status);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size,
                                WINHTTP_NO_HEADER_INDEX) && status == HTTP_STATUS_OK) {
            file = _wfopen(destination, L"wb");
            if (file) {
                ok = true;
                for (;;) {
                    BYTE buffer[32768];
                    DWORD read = 0;
                    if (!WinHttpReadData(request, buffer, sizeof(buffer), &read)) {
                        ok = false;
                        break;
                    }
                    if (!read) break;
                    if (fwrite(buffer, 1, read, file) != read) {
                        ok = false;
                        break;
                    }
                }
                if (fclose(file) != 0) ok = false;
                file = NULL;
            }
        }
    }

    if (file) fclose(file);
    if (!ok) DeleteFileW(destination);
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return ok;
}

static bool dxvk_target_is_64_bit(const wchar_t *target_exe) {
    HANDLE file = CreateFileW(target_exe, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;

    IMAGE_DOS_HEADER dos = {0};
    DWORD read = 0;
    bool is_64_bit = false;
    if (ReadFile(file, &dos, sizeof(dos), &read, NULL) && read == sizeof(dos) &&
        dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew >= 0 &&
        SetFilePointer(file, dos.e_lfanew, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER) {
        DWORD signature = 0;
        WORD machine = 0;
        if (ReadFile(file, &signature, sizeof(signature), &read, NULL) &&
            read == sizeof(signature) && signature == IMAGE_NT_SIGNATURE &&
            ReadFile(file, &machine, sizeof(machine), &read, NULL) && read == sizeof(machine)) {
            is_64_bit = machine == IMAGE_FILE_MACHINE_AMD64;
            if (machine != IMAGE_FILE_MACHINE_AMD64 && machine != IMAGE_FILE_MACHINE_I386) {
                is_64_bit = false;
            }
        }
    }

    CloseHandle(file);
    return is_64_bit;
}

static void dxvk_remove_staging(const wchar_t *archive, const wchar_t *staging,
                                const wchar_t *root, const wchar_t *arch_dir,
                                const wchar_t *const *dll_names, size_t dll_count) {
    static const wchar_t *default_dll_names[] = {
        L"d3d9.dll", L"d3d10core.dll", L"d3d11.dll", L"d3d8.dll", L"dxgi.dll"
    };
    if (!dll_names) {
        dll_names = default_dll_names;
        dll_count = sizeof(default_dll_names) / sizeof(default_dll_names[0]);
    }
    for (size_t i = 0; i < dll_count; i++) {
        wchar_t path[MAX_PATH * 2];
        _snwprintf(path, sizeof(path) / sizeof(path[0]), L"%ls\\%ls", arch_dir, dll_names[i]);
        DeleteFileW(path);
    }
    RemoveDirectoryW(arch_dir);
    RemoveDirectoryW(root);
    RemoveDirectoryW(staging);
    DeleteFileW(archive);
}

igo_status_t igo_install_dxvk(const wchar_t *target_exe, wchar_t *out_version, size_t version_cap) {
    if (!target_exe || !*target_exe || !out_version || version_cap < 4) return IGO_ERR_INVALID_ARG;
    out_version[0] = L'\0';
    wchar_t full_target[MAX_PATH * 2];
    DWORD full_len = GetFullPathNameW(target_exe, (DWORD)(sizeof(full_target) / sizeof(full_target[0])),
                                      full_target, NULL);
    if (!full_len || full_len >= sizeof(full_target) / sizeof(full_target[0])) return IGO_ERR_INVALID_ARG;
    target_exe = full_target;
    DWORD attrs = GetFileAttributesW(target_exe);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) return IGO_ERR_NOT_FOUND;

    bool is_64_bit = dxvk_target_is_64_bit(target_exe);
    if (!is_64_bit) {
        HANDLE file = CreateFileW(target_exe, GENERIC_READ, FILE_SHARE_READ, NULL,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) return IGO_ERR_IO;
        IMAGE_DOS_HEADER dos = {0};
        DWORD read = 0;
        bool valid_x86 = ReadFile(file, &dos, sizeof(dos), &read, NULL) &&
                         read == sizeof(dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
                         dos.e_lfanew >= 0 &&
                         SetFilePointer(file, dos.e_lfanew, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER;
        DWORD signature = 0;
        WORD machine = 0;
        valid_x86 = valid_x86 && ReadFile(file, &signature, sizeof(signature), &read, NULL) &&
                    read == sizeof(signature) && signature == IMAGE_NT_SIGNATURE &&
                    ReadFile(file, &machine, sizeof(machine), &read, NULL) &&
                    read == sizeof(machine) && machine == IMAGE_FILE_MACHINE_I386;
        CloseHandle(file);
        if (!valid_x86) return IGO_ERR_INVALID_ARG;
    }
    char version[64];
    if (!dxvk_latest_version(version, sizeof(version))) return IGO_ERR_IO;

    wchar_t temp_dir[MAX_PATH], archive[MAX_PATH], staging[MAX_PATH];
    DWORD temp_len = GetTempPathW(MAX_PATH, temp_dir);
    if (!temp_len || temp_len >= MAX_PATH || !GetTempFileNameW(temp_dir, L"igo", 0, archive)) return IGO_ERR_IO;
    if (!GetTempFileNameW(temp_dir, L"igo", 0, staging)) {
        DeleteFileW(archive);
        return IGO_ERR_IO;
    }
    DeleteFileW(staging);
    if (!CreateDirectoryW(staging, NULL)) {
        DeleteFileW(archive);
        return IGO_ERR_IO;
    }

    wchar_t wversion[64], version_number[64], url_path[256];
    MultiByteToWideChar(CP_UTF8, 0, version, -1, wversion, 64);
    wcsncpy(version_number, wversion + 1, 63);
    version_number[63] = L'\0';
    _snwprintf(url_path, 256, L"/doitsujin/dxvk/releases/download/%ls/dxvk-%ls.tar.gz",
               wversion, version_number);
    if (!dxvk_http_download(L"github.com", url_path, archive)) {
        DeleteFileW(archive);
        RemoveDirectoryW(staging);
        return IGO_ERR_IO;
    }

    wchar_t root[MAX_PATH], arch_dir[MAX_PATH], game_dir[MAX_PATH * 2];
    _snwprintf(root, MAX_PATH, L"%ls\\dxvk-%ls", staging, version_number);
    const wchar_t *arch = is_64_bit ? L"x64" : L"x32";
    _snwprintf(arch_dir, MAX_PATH, L"%ls\\%ls", root, arch);
    wcsncpy(game_dir, target_exe, (sizeof(game_dir) / sizeof(game_dir[0])) - 1);
    game_dir[(sizeof(game_dir) / sizeof(game_dir[0])) - 1] = L'\0';
    wchar_t *slash = wcsrchr(game_dir, L'\\');
    if (!slash) {
        dxvk_remove_staging(archive, staging, root, arch_dir, NULL, 0);
        return IGO_ERR_INVALID_ARG;
    }
    *slash = L'\0';

    wchar_t command[MAX_PATH * 4];
    _snwprintf(command, sizeof(command) / sizeof(command[0]),
               L"tar.exe -xzf \"%ls\" -C \"%ls\" \"dxvk-%ls/%ls/d3d9.dll\" "
               L"\"dxvk-%ls/%ls/d3d10core.dll\" \"dxvk-%ls/%ls/d3d11.dll\" "
               L"\"dxvk-%ls/%ls/d3d8.dll\" \"dxvk-%ls/%ls/dxgi.dll\"",
               archive, staging, version_number, arch, version_number, arch, version_number, arch,
               version_number, arch, version_number, arch);
    STARTUPINFOW startup = {0};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {0};
    BOOL started = CreateProcessW(NULL, command, NULL, NULL, FALSE, CREATE_NO_WINDOW,
                                  NULL, NULL, &startup, &process);
    if (!started) {
        dxvk_remove_staging(archive, staging, root, arch_dir, NULL, 0);
        return IGO_ERR_IO;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (exit_code != 0) {
        dxvk_remove_staging(archive, staging, root, arch_dir, NULL, 0);
        return IGO_ERR_IO;
    }

    static const wchar_t *dll_names[] = {
        L"d3d9.dll", L"d3d10core.dll", L"d3d11.dll", L"d3d8.dll", L"dxgi.dll"
    };
    igo_status_t result = IGO_OK;
    for (size_t i = 0; i < sizeof(dll_names) / sizeof(dll_names[0]); i++) {
        wchar_t source[MAX_PATH * 2], destination[MAX_PATH * 2];
        _snwprintf(source, sizeof(source) / sizeof(source[0]), L"%ls\\%ls", arch_dir, dll_names[i]);
        _snwprintf(destination, sizeof(destination) / sizeof(destination[0]), L"%ls\\%ls", game_dir, dll_names[i]);
        if (!CopyFileW(source, destination, FALSE)) {
            result = GetLastError() == ERROR_ACCESS_DENIED ? IGO_ERR_ACCESS_DENIED : IGO_ERR_IO;
            break;
        }
    }
    if (result == IGO_OK) result = igo_deploy_dxvk_conf(game_dir);
    dxvk_remove_staging(archive, staging, root, arch_dir, dll_names,
                        sizeof(dll_names) / sizeof(dll_names[0]));
    if (result == IGO_OK) {
        MultiByteToWideChar(CP_UTF8, 0, version, -1, out_version, (int)version_cap);
        out_version[version_cap - 1] = L'\0';
    }
    return result;
}
