#ifndef IGO_H
#define IGO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum igo_status_e {
    IGO_OK = 0,
    IGO_ERR_ACCESS_DENIED = 1,
    IGO_ERR_INVALID_ARG = 2,
    IGO_ERR_IO = 3,
    IGO_ERR_NOT_FOUND = 4,
    IGO_ERR_WIN32 = 5
} igo_status_t;

typedef struct igo_sysinfo_s {
    char cpu_name[128];
    char gpu_desc[128];
    char gpu_driver_version[64];
    char gpu_driver_date[64];
    uint64_t ram_total_mb;
    uint64_t ram_avail_mb;
    bool is_admin;
    bool hvci_enabled;
} igo_sysinfo_t;

typedef struct igo_igcl_info_s {
    bool available;
    uint16_t version_major;
    uint16_t version_minor;
    uint32_t adapter_count;
    uint32_t supported_3d_features;
} igo_igcl_info_t;

typedef struct igo_power_state_s {
    uint32_t intel_gfx_ac;
    uint32_t intel_gfx_dc;
    uint32_t pcie_aspm_ac;
    uint32_t pcie_aspm_dc;
} igo_power_state_t;

typedef struct igo_reg_state_s {
    bool swap_effect_upgrade;
    uint32_t registered_exes;
    bool game_dvr_enabled;
    bool app_capture_enabled;
    bool allow_auto_game_mode;
    bool auto_game_mode_enabled;
    uint32_t mmcss_gpu_priority;
    uint32_t mmcss_priority;
    char mmcss_scheduling[32];
    char mmcss_sfio[32];
    uint32_t system_responsiveness;
    bool enable_transparency;
    bool taskbar_animations;
    bool enable_aero_peek;
    bool uwp_bg_disabled;
} igo_reg_state_t;

typedef struct igo_shader_stats_s {
    uint32_t intel_files;
    uint64_t intel_bytes;
    uint32_t d3d_files;
    uint64_t d3d_bytes;
} igo_shader_stats_t;

typedef struct igo_shader_clear_result_s {
    uint32_t removed_files;
    uint32_t skipped_files;
    uint64_t freed_bytes;
} igo_shader_clear_result_t;

typedef struct igo_options_s {
    bool intel_gfx_max_perf;
    bool pcie_aspm_off;
    bool swap_effect_upgrade;
    bool register_game_exes;
    bool disable_game_dvr;
    bool enable_game_mode;
    bool mmcss_gaming;
    bool dwm_lightweight;
    bool disable_uwp_bg;
} igo_options_t;

/* sysinfo */
bool igo_is_admin(void);
igo_status_t igo_get_sysinfo(igo_sysinfo_t *out);

/* igcl */
igo_status_t igo_igcl_probe(igo_igcl_info_t *out);

/* power */
igo_status_t igo_power_read(igo_power_state_t *out);
igo_status_t igo_power_apply_ac(uint32_t intel_gfx_ac, uint32_t aspm_ac);
igo_status_t igo_power_apply_options(bool intel_gfx_max_perf, bool pcie_aspm_off);

/* registry */
igo_status_t igo_reg_read_state(igo_reg_state_t *out);
igo_status_t igo_reg_apply_options(const igo_options_t *opts, const wchar_t *const *game_dirs,
                                   size_t dir_count, bool dry_run, uint32_t *out_exes);
igo_status_t igo_reg_apply_all(const wchar_t *const *game_dirs, size_t dir_count,
                               bool dry_run, uint32_t *out_exes);
igo_status_t igo_apply_options(const igo_options_t *opts, const wchar_t *const *game_dirs,
                               size_t dir_count, bool dry_run, uint32_t *out_exes);

/* backup */
igo_status_t igo_backup_create_if_missing(const wchar_t *backup_path, bool *out_created);
igo_status_t igo_backup_restore(const wchar_t *backup_path);

/* shaders & dxvk */
igo_status_t igo_shader_get_stats(igo_shader_stats_t *out);
igo_status_t igo_shader_clear(bool dry_run, igo_shader_clear_result_t *out);
igo_status_t igo_deploy_dxvk_conf(const wchar_t *target_dir);
igo_status_t igo_install_dxvk(const wchar_t *target_exe, wchar_t *out_version, size_t version_cap);

/* process */
igo_status_t igo_boost_process(const wchar_t *target, uint32_t *out_count);

/* helpers */
void igo_wide_to_utf8(const wchar_t *wstr, char *out, size_t out_cap);
void igo_json_print_escaped(FILE *out, const char *s);
const char *igo_status_str(igo_status_t st);

#ifdef __cplusplus
}
#endif

#endif /* IGO_H */
