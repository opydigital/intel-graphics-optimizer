# Architecture

The project is plain C11 on the Win32 API. There are no third-party libraries. The only linked libraries are `advapi32`, `powrprof`, `shell32`, `ole32` and, for the GUI, `comctl32`, `gdi32` and `user32`.

```
GUI (gui/src/gui_main.c) ──┐
                           ├──> backend modules (backend/src/igo_*.c) ──> Win32 / IGCL
CLI (backend/src/main.c) ──┘
```

Both front ends link the same backend modules, so behavior is identical. `build-app.bat` compiles the modules once per executable.

## Backend modules

| File | Responsibility |
|---|---|
| `include/igo.h` | Public types (`igo_options_t`, state structs), status codes, function prototypes |
| `igo_sysinfo.c` | CPU/GPU/driver strings from the registry, RAM, admin check, read-only HVCI state |
| `igo_igcl.c` | Loads `ControlLib.dll` dynamically and queries Intel Graphics Control Library: API version, adapter count, number of supported 3D features. Degrades gracefully if the DLL is absent |
| `igo_power.c` | Reads and writes AC/DC power values with `powrprof` |
| `igo_registry.c` | Reads current tweak state and applies options (`igo_apply_options`) |
| `igo_backup.c` | Creates and restores the `.ini` backup |
| `igo_shader.c` | Shader cache stats and cleanup, official DXVK release download/deployment |
| `igo_process.c` | Priority boost by PID or name via a Toolhelp snapshot |

`igo_options_t` holds one boolean per optimization. `igo_apply_options` applies the true ones in their optimized form and the false ones as the Windows default. `main.c` also provides the shared helpers (`igo_wide_to_utf8`, JSON escaping); the GUI supplies its own copies.

## GUI

`gui/src/gui_main.c` is a single-window Win32 app. Layout values are scaled by the monitor DPI. `gui/app.manifest` enables Common Controls v6, Per-Monitor-V2 DPI awareness and `requireAdministrator`; it is embedded through `gui/app.rc` with `windres`.

`IntelGraphicsOptimizer.exe --verify-ui <file.json>` builds the window without showing it, loads real system state, writes the checkbox states to the JSON file and exits. It changes nothing on the system and is useful as a smoke test.

The GUI checks the selected process every two seconds when monitoring is enabled. Its tray icon restores the window or exits the app. A per-session mutex prevents duplicate instances; launching it again restores the existing window. User preferences and the selected process are stored under `HKCU\Software\IntelGraphicsOptimizer`; startup uses the current user's `Run` key and launches the elevated application minimized.

The DXVK installer queries the latest release tag from `api.github.com`, downloads the matching archive over HTTPS from the official `doitsujin/dxvk` GitHub repository, and uses the Windows `tar.exe` utility to extract only the DLLs for the selected executable's PE architecture. It copies those DLLs and `dxvk.conf` beside the executable.

## IGCL note

IGCL initialization needs an application UID. The backend passes an all-zero GUID, which the driver accepts for read-only queries. The 3D capability query returns a count; per-feature get/set calls were not used because they were not reliable across the struct layouts tried, and nothing in the tool depends on them.

## Adding an optimization

1. Add a bool to `igo_options_t` in `igo.h`.
2. Apply it in `igo_reg_apply_options` or `igo_power_apply_options`.
3. Read its state in `igo_reg_read_state` and, if it is a registry value, add it to `BACKUP_ITEMS` in `igo_backup.c`.
4. Add a checkbox and wire it in `gui_main.c`.
5. Document it in `docs/OPTIMIZATIONS.md`.
