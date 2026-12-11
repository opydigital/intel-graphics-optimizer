#include "igo.h"
#include <powrprof.h>
#include <string.h>

/* {44f3beca-a7c0-460e-9df2-bb8b99e0cba6} - Intel(R) Graphics Settings */
static const GUID IGO_GUID_INTEL_GFX_SUB = {
    0x44f3beca, 0xa7c0, 0x460e, {0x9d, 0xf2, 0xbb, 0x8b, 0x99, 0xe0, 0xcb, 0xa6}
};
/* {3619c3f2-afb2-4afc-b0e9-e7fef372de36} - Intel(R) Graphics Power Plan */
static const GUID IGO_GUID_INTEL_GFX_PLAN = {
    0x3619c3f2, 0xafb2, 0x4afc, {0xb0, 0xe9, 0xe7, 0xfe, 0xf3, 0x72, 0xde, 0x36}
};
/* {501a4d13-42af-4429-9fd1-a8218c268e20} - SUB_PCIEXPRESS */
static const GUID IGO_GUID_SUB_PCIEXPRESS = {
    0x501a4d13, 0x42af, 0x4429, {0x9f, 0xd1, 0xa8, 0x21, 0x8c, 0x26, 0x8e, 0x20}
};
/* {ee12f906-d277-404b-b6da-e5fa1a576df5} - ASPM */
static const GUID IGO_GUID_PCIE_ASPM = {
    0xee12f906, 0xd277, 0x404b, {0xb6, 0xda, 0xe5, 0xfa, 0x1a, 0x57, 0x6d, 0xf5}
};

static igo_status_t win32_err_to_igo(DWORD err) {
    if (err == ERROR_ACCESS_DENIED) return IGO_ERR_ACCESS_DENIED;
    if (err == ERROR_FILE_NOT_FOUND) return IGO_ERR_NOT_FOUND;
    return IGO_ERR_WIN32;
}

igo_status_t igo_power_read(igo_power_state_t *out) {
    if (!out) return IGO_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    GUID *active = NULL;
    DWORD err = PowerGetActiveScheme(NULL, &active);
    if (err != ERROR_SUCCESS || !active) {
        return win32_err_to_igo(err);
    }

    DWORD val = 0;
    if (PowerReadACValueIndex(NULL, active, &IGO_GUID_INTEL_GFX_SUB, &IGO_GUID_INTEL_GFX_PLAN, &val) == ERROR_SUCCESS) {
        out->intel_gfx_ac = val;
    }
    if (PowerReadDCValueIndex(NULL, active, &IGO_GUID_INTEL_GFX_SUB, &IGO_GUID_INTEL_GFX_PLAN, &val) == ERROR_SUCCESS) {
        out->intel_gfx_dc = val;
    }
    if (PowerReadACValueIndex(NULL, active, &IGO_GUID_SUB_PCIEXPRESS, &IGO_GUID_PCIE_ASPM, &val) == ERROR_SUCCESS) {
        out->pcie_aspm_ac = val;
    }
    if (PowerReadDCValueIndex(NULL, active, &IGO_GUID_SUB_PCIEXPRESS, &IGO_GUID_PCIE_ASPM, &val) == ERROR_SUCCESS) {
        out->pcie_aspm_dc = val;
    }

    LocalFree(active);
    return IGO_OK;
}

igo_status_t igo_power_apply_ac(uint32_t intel_gfx_ac, uint32_t aspm_ac) {
    GUID *active = NULL;
    DWORD err = PowerGetActiveScheme(NULL, &active);
    if (err != ERROR_SUCCESS || !active) {
        return win32_err_to_igo(err);
    }

    igo_status_t status = IGO_OK;
    err = PowerWriteACValueIndex(NULL, active, &IGO_GUID_INTEL_GFX_SUB, &IGO_GUID_INTEL_GFX_PLAN, intel_gfx_ac);
    if (err != ERROR_SUCCESS) {
        status = win32_err_to_igo(err);
        goto cleanup;
    }

    err = PowerWriteACValueIndex(NULL, active, &IGO_GUID_SUB_PCIEXPRESS, &IGO_GUID_PCIE_ASPM, aspm_ac);
    if (err != ERROR_SUCCESS) {
        status = win32_err_to_igo(err);
        goto cleanup;
    }

    err = PowerSetActiveScheme(NULL, active);
    if (err != ERROR_SUCCESS) {
        status = win32_err_to_igo(err);
    }

cleanup:
    LocalFree(active);
    return status;
}

igo_status_t igo_power_apply_options(bool intel_gfx_max_perf, bool pcie_aspm_off) {
    return igo_power_apply_ac(intel_gfx_max_perf ? 2u : 1u, pcie_aspm_off ? 0u : 1u);
}
