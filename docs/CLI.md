# CLI Reference (`igo_backend.exe`)

Build with `build-app.bat` (or `backend\build.bat` for the CLI only). Output goes to `backend\build\igo_backend.exe`.

All commands accept `--json` for machine-readable output. Exit code is `0` on success and `1` on error. Errors in JSON mode look like:

```json
{"ok": false, "error": "access_denied", "message": "..."}
```

Error codes: `access_denied`, `invalid_arg`, `io_error`, `not_found`, `win32_error`.

## Commands

### `status [--json]`
Read-only diagnostics: CPU, GPU and driver, RAM, Intel Graphics Control Library (IGCL) probe, AC/DC power values, registry state, shader cache size, HVCI state, admin status.

### `apply [--dry-run] [--games-dir <dir>] [--backup <file.ini>] [--json]`
Applies **all** optimizations (use the GUI for per-option selection). Requires administrator rights unless `--dry-run`. Creates the backup file if it does not exist yet. With `--dry-run` nothing is written; the command only counts the game executables it would register.

### `restore [--backup <file.ini>] [--json]`
Restores power and registry values from the backup file. Requires administrator rights.

### `clear-shaders [--dry-run] [--json]`
Deletes Intel and D3D shader cache files. With `--dry-run` it only reports what would be removed.

### `deploy-dxvk <game_dir> [--json]`
Writes the tuned `dxvk.conf` into `<game_dir>`. The folder is created if missing.

### `install-dxvk <game.exe> [--json]`
Downloads the latest official DXVK release from GitHub, detects the executable's PE architecture, and deploys the matching DXVK DLLs plus `dxvk.conf` beside the executable. Requires internet access and Windows `tar.exe`. Existing files with the same names are overwritten.

### `boost-process <pid|name.exe> [--json]`
Sets High priority on one process (PID) or every process matching the executable name.

### `--help`, `-h`
Prints usage.

## `status --json` schema

```json
{
  "ok": true,
  "system":   { "cpu": "", "gpu": "", "driver_version": "", "driver_date": "",
                "ram_total_mb": 0, "ram_avail_mb": 0, "is_admin": true },
  "security": { "hvci_enabled": true },
  "igcl":     { "available": true, "version": "1.1", "adapter_count": 1, "supported_3d_features": 0 },
  "power":    { "intel_gfx_ac": 0, "intel_gfx_dc": 0, "pcie_aspm_ac": 0, "pcie_aspm_dc": 0 },
  "registry": { "swap_effect_upgrade": true, "registered_exes": 0, "game_dvr_enabled": false,
                "app_capture_enabled": false, "allow_auto_game_mode": true,
                "auto_game_mode_enabled": true, "mmcss_gpu_priority": 0, "mmcss_priority": 0,
                "mmcss_scheduling": "", "mmcss_sfio": "", "system_responsiveness": 0,
                "enable_transparency": false, "taskbar_animations": false,
                "enable_aero_peek": false, "uwp_bg_disabled": true },
  "shaders":  { "intel_files": 0, "intel_bytes": 0, "d3d_files": 0, "d3d_bytes": 0 }
}
```

## Backup file

`igo-backend-backup.ini` is a plain `key=value` file written next to the executable (or to the `--backup` path). It stores the AC power values and, for each registry value touched, whether it existed and what it contained. It is created once and never overwritten by `apply`.
