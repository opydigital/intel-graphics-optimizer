# Build and Hardware Validation

## Test environment

The application was built and its read-only diagnostics were run on this real Windows 11 Pro machine (build 26300):

- CPU: 12th Gen Intel Core i3-1215U
- GPU: Intel UHD Graphics
- Memory: 16 GB
- Intel Graphics Control Library: available, version 1.1; one adapter and six reported 3D features
- Graphics driver: 32.0.101.7088 (June 17, 2026)

## Results

| Test | Result | Notes |
|---|---|---|
| `build-app.bat` | Passed | Built the Win32 GUI and C CLI with MinGW-w64. |
| `igo_backend.exe status --json` | Passed | Read system, driver, IGCL, power, registry, and shader-cache state without modifying settings. |
| CLI help | Passed | Includes the DXVK installation command and English-US usage text. |
| DXVK deployment | Passed | Downloaded official DXVK v3.2.1 and verified all five DLLs plus `dxvk.conf` in an isolated temporary folder using both 32-bit and 64-bit test executables. The temporary test folder was removed afterward. |
| Interactive GUI and tray behavior | Not run | The application manifest requests Administrator elevation; interactive UAC/desktop behavior was not exercised in this build session. |
| Real-game compatibility and performance | Not measured | No game launch, anti-cheat test, FPS benchmark, or before/after performance comparison was performed. |

Build and diagnostic results are not a substitute for testing the target game on the user's own hardware. The DXVK integration test did not launch a game or measure FPS. DXVK must only be used with offline or single-player games; do not install it in games that use anti-cheat.

## Recommended manual validation

1. Back up the target game folder and install DXVK only in an offline/single-player game.
2. Launch the game normally and confirm it starts before measuring performance.
3. Compare the same scene, resolution, graphics settings, power mode, and driver version with and without DXVK. Record average FPS and frame-time consistency; do not claim a performance improvement unless the measurements support it.
4. Select a harmless test executable in the process monitor, verify that High priority is applied when it starts, then minimize the optimizer and restore it from the notification area.
5. Enable Windows startup only if the repeated UAC confirmation at sign-in is acceptable. The GUI requests Administrator rights, so Windows may display a UAC prompt each time the startup entry runs.
6. Remove the startup option after testing if it is no longer needed. Restore the original game-folder DLLs from the backup you created before uninstalling DXVK.
