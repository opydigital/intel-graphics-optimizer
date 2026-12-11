#include "igo.h"
#include <string.h>

static bool read_reg_sz_utf8(HKEY root, const wchar_t *subkey, const wchar_t *val_name,
                             char *out, size_t out_cap) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t wbuf[512];
    DWORD cb = sizeof(wbuf);
    DWORD type = 0;
    LSTATUS st = RegQueryValueExW(hKey, val_name, NULL, &type, (LPBYTE)wbuf, &cb);
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
        return false;
    }
    wbuf[511] = L'\0';
    igo_wide_to_utf8(wbuf, out, out_cap);
    return true;
}

static bool read_reg_dword(HKEY root, const wchar_t *subkey, const wchar_t *val_name, DWORD *out) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD val = 0;
    DWORD cb = sizeof(val);
    DWORD type = 0;
    LSTATUS st = RegQueryValueExW(hKey, val_name, NULL, &type, (LPBYTE)&val, &cb);
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS || type != REG_DWORD) {
        return false;
    }
    *out = val;
    return true;
}

bool igo_is_admin(void) {
    HANDLE hToken = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        return false;
    }
    TOKEN_ELEVATION elev;
    DWORD cb = 0;
    bool elevated = false;
    if (GetTokenInformation(hToken, TokenElevation, &elev, sizeof(elev), &cb)) {
        elevated = (elev.TokenIsElevated != 0);
    }
    CloseHandle(hToken);
    return elevated;
}

igo_status_t igo_get_sysinfo(igo_sysinfo_t *out) {
    if (!out) return IGO_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    out->is_admin = igo_is_admin();

    if (!read_reg_sz_utf8(HKEY_LOCAL_MACHINE,
                          L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                          L"ProcessorNameString",
                          out->cpu_name, sizeof(out->cpu_name))) {
        snprintf(out->cpu_name, sizeof(out->cpu_name), "Unknown");
    }

    const wchar_t *gpu_key =
        L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000";
    if (!read_reg_sz_utf8(HKEY_LOCAL_MACHINE, gpu_key, L"DriverDesc",
                          out->gpu_desc, sizeof(out->gpu_desc))) {
        snprintf(out->gpu_desc, sizeof(out->gpu_desc), "Unknown");
    }
    if (!read_reg_sz_utf8(HKEY_LOCAL_MACHINE, gpu_key, L"DriverVersion",
                          out->gpu_driver_version, sizeof(out->gpu_driver_version))) {
        snprintf(out->gpu_driver_version, sizeof(out->gpu_driver_version), "Unknown");
    }
    if (!read_reg_sz_utf8(HKEY_LOCAL_MACHINE, gpu_key, L"DriverDate",
                          out->gpu_driver_date, sizeof(out->gpu_driver_date))) {
        snprintf(out->gpu_driver_date, sizeof(out->gpu_driver_date), "Unknown");
    }

    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        out->ram_total_mb = ms.ullTotalPhys / (1024ULL * 1024ULL);
        out->ram_avail_mb = ms.ullAvailPhys / (1024ULL * 1024ULL);
    }

    DWORD hvci = 0;
    if (read_reg_dword(HKEY_LOCAL_MACHINE,
                       L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity",
                       L"Enabled", &hvci)) {
        out->hvci_enabled = (hvci != 0);
    }

    return IGO_OK;
}
