# Changelog

## [1.0.0] - 2026-12-12

### Added

- Native Windows GUI and C CLI for safe, reversible Intel integrated graphics optimizations.
- DXVK installer that downloads the latest official release and deploys architecture-matched DLLs and `dxvk.conf`.
- Optional real-time process priority monitoring, system tray support, and Windows logon startup.
- PowerShell apply, restore, and shader-cache cleanup tools.
- CLI JSON output, system diagnostics, backup and restore, and shader-cache management.
- English (United States) UI and project documentation.

### Validated

- GUI and CLI build with MinGW-w64 on Windows 11 Pro x64.
- Read-only system diagnostics on Intel Core i3-1215U / Intel UHD Graphics.
- DXVK v3.2.1 deployment for x86 and x64 test executables in isolated temporary directories.

### Limitations

- Interactive GUI/tray behavior and game compatibility were not tested as part of this release build.
- No gameplay or before/after performance benchmark was performed.
- DXVK must only be installed in offline or single-player games; do not use it with anti-cheat software.
