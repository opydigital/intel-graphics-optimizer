# Intel Graphics Optimizer

A safe, reversible toolkit for squeezing more gaming performance out of **Intel integrated graphics** on Windows 10/11 laptops. It was built and tested on a Dell Inspiron 15 3520 (Core i3-1215U, Intel UHD Graphics with 64 EUs, 16 GB dual-channel RAM, 120 Hz panel), but the tweaks are generic to Intel iGPUs.

**Design rule: security is never touched.** The tool does not disable or modify VBS, Memory Integrity (HVCI), Microsoft Defender, third-party antivirus, the firewall, SmartScreen or UAC. It only *reads* the HVCI state to display it. Battery (DC) power settings are left alone; only plugged-in (AC) settings are changed.

## What's inside

| Component | Path | Description |
|---|---|---|
| GUI application | [`gui/`](gui) | Native Win32 app (C11, no runtime dependencies). Pick individual optimizations and run gaming tools. |
| C backend / CLI | [`backend/`](backend) | Library modules plus `igo_backend.exe`, a CLI with human-readable and `--json` output. |
| PowerShell scripts | repo root | `Apply-IntelGPUOptimizations.ps1`, `Restore-OriginalSettings.ps1`, `Clear-IntelShaderCache.ps1`. The original, script-only version of the optimizer. |
| DXVK template | [`dxvk.conf`](dxvk.conf) | Config tuned for Intel UHD (64 EUs, shared memory). |
| Docs | [`docs/`](docs) | Details on every tweak, the CLI, and the architecture. |

## Requirements

- Windows 10 or 11 (x64)
- Administrator rights (the GUI requests elevation through its manifest)
- To build from source: a MinGW-w64 GCC toolchain. [w64devkit](https://github.com/skeeto/w64devkit) extracted to `C:\w64devkit` is detected automatically.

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

1. Intel Graphics Power Plan → Maximum Performance (AC only)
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
- **DXVK config installer** that writes the tuned `dxvk.conf` into a game folder.
- **Process priority** that sets a running game to High priority, which helps keep its main thread on the P-cores of a hybrid CPU.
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

DXVK translates DirectX 9/10/11 to Vulkan and can reduce stutter on Intel iGPUs in some titles. To use it, copy the DXVK DLLs (`d3d9.dll`, or `d3d11.dll` + `dxgi.dll`, matching the game's bitness) into the game folder next to the `.exe`, together with `dxvk.conf`.

> **Use DXVK only in offline / single-player games.** Never use it with games that rely on anti-cheat. Replacing DirectX DLLs can trigger bans.

## Known limitations

- The default game scan folders are hard-coded to `D:\SteamLibrary\steamapps\common` and `D:\Games`. Use the extra-folder field (GUI) or `--games-dir` (CLI) for other locations.
- GPU details are read from the display class registry key `...\{4d36e968-...}\0000`, so a machine with several display adapters may report a different adapter.
- The Intel power-plan setting only exists when the Intel graphics driver exposes it.
- In the GUI, **unchecking** an option and applying writes the Windows default for that setting. It does not restore your backup; use *Restore Backup* for that.
- The C backend's restore returns the power and registry settings it backs up. It does **not** remove the per-game `GpuPreference` entries it registered. The PowerShell restore script does.
- Gains depend on the game. These tweaks remove overhead and avoid power-saving behavior, but they cannot raise the hardware ceiling (memory bandwidth, shared TDP).

## Disclaimer

This software changes Windows registry and power settings. A backup is created and restore tools are provided, but you use it at your own risk. Review [docs/OPTIMIZATIONS.md](docs/OPTIMIZATIONS.md) before applying.
