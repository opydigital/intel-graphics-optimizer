# Intel Graphics Optimizer

[![Latest release](https://img.shields.io/github/v/release/opydigital/intel-graphics-optimizer?label=latest%20release)](https://github.com/opydigital/intel-graphics-optimizer/releases/latest)
[![Release downloads](https://img.shields.io/github/downloads/opydigital/intel-graphics-optimizer/total)](https://github.com/opydigital/intel-graphics-optimizer/releases)

A safe, reversible toolkit for improving gaming performance on **Intel integrated graphics** in Windows 10/11. Hardware-specific validation and the current build test results are documented in [docs/TESTING.md](docs/TESTING.md).

See [CHANGELOG.md](CHANGELOG.md) for release history.

**Design rule: security is never touched.** The tool does not disable or modify VBS, Memory Integrity (HVCI), Microsoft Defender, third-party antivirus, the firewall, SmartScreen or UAC. It only *reads* the HVCI state to display it. Battery (DC) power settings are left alone; only plugged-in (AC) settings are changed.

## What's inside

| Component | Path | Description |
|---|---|---|
| GUI application | [`gui/`](gui) | Native Win32 app (C11). Pick individual optimizations and run gaming tools. |
| C backend / CLI | [`backend/`](backend) | Shared backend modules plus `igo_backend.exe`, a CLI with human-readable and `--json` output. |
| PowerShell scripts | repo root | `Apply-IntelGPUOptimizations.ps1`, `Restore-OriginalSettings.ps1`, `Clear-IntelShaderCache.ps1`. The original, script-only version of the optimizer. |
| DXVK template | [`dxvk.conf`](dxvk.conf) | Config tuned for Intel UHD (64 EUs, shared memory). |
| Docs | [`docs/`](docs) | Details on every tweak, the CLI, and the architecture. |

## Download

Download the latest portable x64 release from [GitHub Releases](https://github.com/opydigital/intel-graphics-optimizer/releases/latest). Extract the ZIP and run `IntelGraphicsOptimizer.exe`. Windows will request Administrator approval because the application can change system settings. The release includes the GUI, CLI, configuration template, and documentation; no installer is required.

To build from source instead, see [Build](#build).

## Requirements

- Windows 10 or 11 (x64)
- Administrator rights (the GUI requests elevation through its manifest)
- To build from source: a MinGW-w64 GCC toolchain. [w64devkit](https://github.com/skeeto/w64devkit) extracted to `C:\w64devkit` is detected automatically.
- To install DXVK: an internet connection to the official GitHub release/API endpoints and Windows `tar.exe` (included with supported Windows 10/11 versions).

## Build

```bat
build-app.bat
```

This produces:

- `IntelGraphicsOptimizer.exe` (GUI, in the repo root)
- `backend\build\igo_backend.exe` (CLI)

`build-app.bat` looks for `gcc` and `windres` in `C:\w64devkit\bin`, then on `PATH`, then in common WinLibs/MinGW/MSYS2 locations. A `backend/CMakeLists.txt` is also provided for the CLI.

Compiled binaries are git-ignored; build them locally.

## Usage

### GUI

Run `IntelGraphicsOptimizer.exe`. On launch it reads the current system state and ticks the checkboxes accordingly.

**Optimizations (individually selectable):**

1. Intel Graphics Power Plan -> Maximum Performance (AC only)
2. PCI Express ASPM → Off (AC only)
3. Windowed-game optimizations (`SwapEffectUpgradeEnable`)
4. Register installed games for high-performance GPU (`GpuPreference=2`), with an optional extra folder
5. Disable Game DVR / background capture
6. Enable Game Mode
7. MMCSS gaming priority (`Tasks\Games` High, `SystemResponsiveness=10`)
8. Lighter DWM (transparency, taskbar animations and Aero Peek off)
9. Disable background UWP (Store) apps

**Tools:**

- **Shader cache cleaner** for `Intel\ShaderCache` and `D3DSCache` (files in use are skipped).
- **DXVK installer** that downloads the latest official DXVK release, detects the selected game's 32/64-bit architecture, and deploys the matching DLLs plus the tuned `dxvk.conf`.
- **Process priority monitor** that watches a selected process every two seconds and applies High priority while it runs. This is a runtime process setting, not a permanent Windows-wide priority change. Minimize the app to the system tray; optionally start it minimized at Windows logon (Windows may show a UAC prompt because the app requests Administrator rights).
- **Restore Backup** that restores the values saved before the first apply.

A backup (`igo-backend-backup.ini`, next to the executable) is created automatically before the first apply.

### CLI

```bat
igo_backend.exe status --json
igo_backend.exe apply --dry-run --json
igo_backend.exe apply
igo_backend.exe restore
igo_backend.exe clear-shaders --dry-run
igo_backend.exe deploy-dxvk "D:\Games\MyGame"
igo_backend.exe install-dxvk "D:\Games\MyGame\MyGame.exe"
igo_backend.exe boost-process MyGame.exe
```

See [docs/CLI.md](docs/CLI.md) for the full reference and JSON schema.

### PowerShell scripts

Run from an elevated PowerShell:

```powershell
.\Apply-IntelGPUOptimizations.ps1   # creates backup-original-settings.json on first run, then applies
.\Restore-OriginalSettings.ps1      # restores from that backup
.\Clear-IntelShaderCache.ps1        # on-demand shader cache cleanup
```

## DXVK notes

DXVK translates DirectX 8/9/10/11 to Vulkan and can reduce stutter on Intel iGPUs in some titles. The GUI and `install-dxvk` CLI command download the latest release from the official [doitsujin/dxvk](https://github.com/doitsujin/dxvk) repository, detect the selected executable's architecture, and copy the matching DLLs and `dxvk.conf` beside it. Existing files with the same names are overwritten; back up game-folder modifications first.

> **Use DXVK only in offline / single-player games.** Never use it with games that rely on anti-cheat. Replacing DirectX DLLs can trigger bans.

## Validation

See [docs/TESTING.md](docs/TESTING.md) for build, smoke-test, DXVK deployment, and real-hardware validation status. A successful build or deployment test does not establish game compatibility or a performance improvement.

## Known limitations

- The default game scan folders are hard-coded to `D:\SteamLibrary\steamapps\common` and `D:\Games`. Use the extra-folder field (GUI) or `--games-dir` (CLI) for other locations.
- GPU details are read from the display class registry key `...\{4d36e968-...}\0000`, so a machine with several display adapters may report a different adapter.
- The Intel power-plan setting only exists when the Intel graphics driver exposes it.
- In the GUI, **unchecking** an option and applying writes the Windows default for that setting. It does not restore your backup; use *Restore Backup* for that.
- The C backend's restore returns the power and registry settings it backs up. It does **not** remove the per-game `GpuPreference` entries it registered. The PowerShell restore script does.
- Gains depend on the game. These tweaks remove overhead and avoid power-saving behavior, but they cannot raise the hardware ceiling (memory bandwidth, shared TDP).

## Disclaimer

This software changes Windows registry and power settings. A backup is created and restore tools are provided, but you use it at your own risk. Review [docs/OPTIMIZATIONS.md](docs/OPTIMIZATIONS.md) before applying.
