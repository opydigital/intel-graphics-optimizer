#include "igo.h"
#include <stdlib.h>
#include <tlhelp32.h>

static bool is_numeric_wstr(const wchar_t *s) {
    if (!s || !*s) return false;
    for (const wchar_t *p = s; *p; p++) {
        if (*p < L'0' || *p > L'9') return false;
    }
    return true;
}

static igo_status_t boost_pid(DWORD pid) {
    HANDLE hProc = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) {
        return (GetLastError() == ERROR_ACCESS_DENIED) ? IGO_ERR_ACCESS_DENIED : IGO_ERR_WIN32;
    }
    BOOL ok = SetPriorityClass(hProc, HIGH_PRIORITY_CLASS);
    DWORD err = GetLastError();
    CloseHandle(hProc);
    if (!ok) {
        return (err == ERROR_ACCESS_DENIED) ? IGO_ERR_ACCESS_DENIED : IGO_ERR_WIN32;
    }
    return IGO_OK;
}

igo_status_t igo_boost_process(const wchar_t *target, uint32_t *out_count) {
    if (!target || !*target || !out_count) return IGO_ERR_INVALID_ARG;
    *out_count = 0;

    if (is_numeric_wstr(target)) {
        DWORD pid = (DWORD)wcstoul(target, NULL, 10);
        if (pid == 0) return IGO_ERR_INVALID_ARG;
        igo_status_t st = boost_pid(pid);
        if (st == IGO_OK) *out_count = 1;
        return st;
    }

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return IGO_ERR_WIN32;
    }

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    uint32_t count = 0;
    igo_status_t last_err = IGO_ERR_NOT_FOUND;

    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, target) == 0) {
                igo_status_t st = boost_pid(pe.th32ProcessID);
                if (st == IGO_OK) {
                    count++;
                } else {
                    last_err = st;
                }
            }
        } while (Process32NextW(snap, &pe));
    }

    CloseHandle(snap);
    *out_count = count;
    return (count > 0) ? IGO_OK : last_err;
}
