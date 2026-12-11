#include "igo.h"
#include <string.h>

#pragma pack(push, 8)
typedef struct ctl_init_args_s {
    uint32_t Size;
    uint8_t Version;
    uint32_t AppVersion;
    uint32_t flags;
    uint32_t SupportedVersion;
    GUID ApplicationUID;
} ctl_init_args_t;

typedef struct ctl_3d_feature_caps_s {
    uint32_t Size;
    uint8_t Version;
    uint32_t NumSupportedFeatures;
    void *pFeatureDetails;
} ctl_3d_feature_caps_t;
#pragma pack(pop)

typedef uint32_t (__cdecl *pfn_ctlInit)(ctl_init_args_t *pInitDesc, void **phAPIHandle);
typedef uint32_t (__cdecl *pfn_ctlClose)(void *hAPIHandle);
typedef uint32_t (__cdecl *pfn_ctlEnumerateDevices)(void *hAPIHandle, uint32_t *pCount, void **phDevices);
typedef uint32_t (__cdecl *pfn_ctlGetSupported3DCapabilities)(void *hDAhandle, ctl_3d_feature_caps_t *pFeatureCaps);

igo_status_t igo_igcl_probe(igo_igcl_info_t *out) {
    if (!out) return IGO_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    HMODULE hMod = LoadLibraryW(L"ControlLib.dll");
    if (!hMod) {
        return IGO_OK; /* Graceful degradation when ControlLib.dll is absent */
    }

    pfn_ctlInit fnInit = (pfn_ctlInit)(void *)GetProcAddress(hMod, "ctlInit");
    pfn_ctlClose fnClose = (pfn_ctlClose)(void *)GetProcAddress(hMod, "ctlClose");
    pfn_ctlEnumerateDevices fnEnum = (pfn_ctlEnumerateDevices)(void *)GetProcAddress(hMod, "ctlEnumerateDevices");
    pfn_ctlGetSupported3DCapabilities fn3DCaps =
        (pfn_ctlGetSupported3DCapabilities)(void *)GetProcAddress(hMod, "ctlGetSupported3DCapabilities");

    if (!fnInit || !fnClose || !fnEnum || !fn3DCaps) {
        FreeLibrary(hMod);
        return IGO_OK;
    }

    ctl_init_args_t init;
    memset(&init, 0, sizeof(init));
    init.Size = (uint32_t)sizeof(init);
    init.Version = 0;
    init.AppVersion = 0x00010001u;
    init.flags = 0;

    void *hApi = NULL;
    uint32_t rc = fnInit(&init, &hApi);
    if (rc != 0 || !hApi) {
        FreeLibrary(hMod);
        return IGO_OK;
    }

    out->available = true;
    out->version_major = (uint16_t)((init.SupportedVersion >> 16) & 0xFFFFu);
    out->version_minor = (uint16_t)(init.SupportedVersion & 0xFFFFu);

    uint32_t count = 0;
    if (fnEnum(hApi, &count, NULL) == 0 && count > 0) {
        void *devs[8];
        uint32_t cap = (count > 8) ? 8 : count;
        if (fnEnum(hApi, &cap, devs) == 0 && cap > 0) {
            out->adapter_count = count;
            ctl_3d_feature_caps_t caps;
            memset(&caps, 0, sizeof(caps));
            caps.Size = (uint32_t)sizeof(caps);
            caps.Version = 0;
            if (fn3DCaps(devs[0], &caps) == 0) {
                out->supported_3d_features = caps.NumSupportedFeatures;
            }
        }
    }

    fnClose(hApi);
    FreeLibrary(hMod);
    return IGO_OK;
}
