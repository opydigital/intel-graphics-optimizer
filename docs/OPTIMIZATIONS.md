# Optimizations Reference

Every change the optimizer can make, where it lives, and what it does. All values below are the optimized state; "default" is what Windows uses when unset.

## Power (AC only, DC is never modified)

| Setting | GUID / location | Optimized | Typical default |
|---|---|---|---|
| Intel(R) Graphics Power Plan | subgroup `44f3beca-a7c0-460e-9df2-bb8b99e0cba6`, setting `3619c3f2-afb2-4afc-b0e9-e7fef372de36` | `2` (Maximum Performance) | `1` (Balanced) |
| PCI Express Link State Power Management (ASPM) | `SUB_PCIEXPRESS` / `ASPM` | `0` (Off) | `1` (Moderate) |

Applied with the Win32 Power API in the C backend (`PowerWriteACValueIndex`) or with `powercfg /setacvalueindex` in the PowerShell script, then the active scheme is re-applied.

## DirectX and games (HKCU)

| Setting | Key | Optimized |
|---|---|---|
| Windowed-game optimizations | `Software\Microsoft\DirectX\UserGpuPreferences` → `DirectXUserGlobalSettings` | contains `SwapEffectUpgradeEnable=1;` (existing flags are preserved) |
| High-performance GPU per game | same key, one value per `.exe` path | `GpuPreference=2;` |
| Game DVR | `System\GameConfigStore` → `GameDVR_Enabled`; `Software\Microsoft\Windows\CurrentVersion\GameDVR` → `AppCaptureEnabled` | `0` |
| Game Mode | `Software\Microsoft\GameBar` → `AllowAutoGameMode`, `AutoGameModeEnabled` | `1` |

Game registration scans folders recursively and skips helper executables whose names start with `unins`, `crash`, `unitycrashhandler`, `redist`, `dxsetup` or `vcredist`.

## Scheduling (HKLM)

Under `SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia\SystemProfile`:

| Value | Optimized | Default |
|---|---|---|
| `Tasks\Games` → `GPU Priority` | `8` | `8` |
| `Tasks\Games` → `Priority` | `6` | `2` |
| `Tasks\Games` → `Scheduling Category` | `High` | `Medium` |
| `Tasks\Games` → `SFIO Priority` | `High` | `Normal` |
| `SystemResponsiveness` | `10` | `20` |

## Interface load (HKCU)

| Value | Key | Optimized |
|---|---|---|
| `EnableTransparency` | `Software\Microsoft\Windows\CurrentVersion\Themes\Personalize` | `0` |
| `TaskbarAnimations` | `Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced` | `0` |
| `EnableAeroPeek` | `Software\Microsoft\Windows\DWM` | `0` |
| `GlobalUserDisabled` | `Software\Microsoft\Windows\CurrentVersion\BackgroundAccessApplications` | `1` |

Less compositor work helps most when playing windowed or borderless, for example with Lossless Scaling.

## On-demand tools

- **Shader cache cleanup**: deletes files under `%USERPROFILE%\AppData\LocalLow\Intel\ShaderCache` and `%LOCALAPPDATA%\D3DSCache`. Games rebuild shaders afterwards, so expect brief stutter on the next run. Clean after a driver update or if a game stutters because of a corrupt cache.
- **DXVK installation**: downloads the latest official DXVK release, detects the selected executable's 32/64-bit PE architecture, then deploys matching D3D8/9/10/11 and DXGI DLLs plus `dxvk.conf`. Existing files with the same names are overwritten.
- **Process priority**: `SetPriorityClass(HIGH_PRIORITY_CLASS)` by PID or executable name. Optional monitoring checks the selected executable every two seconds and reapplies High priority when it starts; the app can be minimized to the tray and optionally registered to start at Windows logon.

## Deliberately NOT done

These are common in "Windows boost" tools. They were evaluated and rejected here:

- Disabling VBS / HVCI, CPU mitigations or Defender: conflicts with the security requirement.
- `TdrLevel = 0`: turns off GPU hang recovery, so one bad shader can freeze the whole machine.
- Disabling GPU preemption: can freeze the desktop on an iGPU.
- Disabling core parking / power throttling on a 15 W laptop: wastes power budget the iGPU shares.
- Disabling memory compression or enabling `LargeSystemCache`: hurts when RAM is shared with the iGPU.
- Forced `AutoEndTasks` and very short kill timeouts: can kill work applications without saving.
- Legacy `HKLM\SOFTWARE\Intel\GMM\DedicatedSegmentSize`: ignored by current DCH drivers, which size shared memory dynamically.

Manual steps outside this tool that tend to matter more: run the game at 720p or lower with an upscaler, cap the frame rate to a divisor of the refresh rate (30/40 on a 120 Hz panel), set the vendor thermal profile to its highest performance mode while plugged in, and keep games on an SSD.
