# Troubleshooting Air XR

## No motion or stereo output

1. Close other tracking apps. Verify the Air appears in Device Manager as USB `VID_3318&PID_0424` with sensor interface `MI_03`. Reconnect with a cable or adapter that carries USB data and DisplayPort video.
2. With SteamVR closed, run **Check Air.cmd**. Hold still until tracking begins, then turn left, look up and tilt. The command reports angles and peak movement over 20 seconds. It also checks the stereo display, so a working sensor alone is insufficient for a successful exit code.
3. Use Windows **Extend** mode and keep the Air secondary in landscape. The driver looks for an Air display name or MRG monitor ID at 3840 × 1080. Keep desktop windows off the display.
4. If switching fails, reconnect the glasses. Use the glasses’ stereo control or run `.\air-check.exe --stereo` to request 60 Hz stereo. After closing SteamVR, `.\air-check.exe --mirror` requests 1920 × 1080 at 120 Hz. Verify the resulting resolution in Windows.
5. Restart SteamVR after a disconnect, mode change or driver update. If detection fails, check SteamVR’s add-on manager for **xrealair** and review `vrserver.txt` and `vrcompositor.txt` in the Steam logs folder.

## View points down or appears too low

Hold still for initial calibration. Looking up at a monitor should not define the horizon. Face forward through the glasses and press **F8**. If the horizon is still too high, use **Up 2°**. Recenter clears pitch adjustments. A game may also have its own seated origin or theater screen.

For vertical position, run `.\build\pose.exe` with SteamVR active. It reports the seated, standing and raw transforms. A seated height of zero can be normal. A standing height near zero with a raw height of 1.20 m suggests a room offset.

Only if that offset is wrong, back up `Steam\config\chaperone_info.vrchap` and run `.\build\pose.exe --fix-air-height`. This writes a persistent SteamVR room calibration change for the Air universe. It sets the standing origin’s vertical offset to zero. Restart SteamVR and check the readings again.

## Runtime recovery

The panel reads the registered SteamVR path. The runtime switcher, manual registration scripts and pose tool expect SteamVR under `C:\Program Files (x86)\Steam\steamapps\common\SteamVR`. Automatic switching also expects Oculus under `C:\Program Files\Oculus`. For other layouts select SteamVR manually in its OpenXR settings and restore your previous runtime yourself afterward.

The helper saves the original Oculus manifest in `AirXRPreviousRuntime` beside `ActiveRuntime` in the 64-bit registry key `HKLM\SOFTWARE\Khronos\OpenXR\1`. It monitors the panel and restores the saved setting after normal exit or a panel crash. If SteamVR was already the default, it stays selected. A different runtime selected externally during the session is preserved.

After power loss or a failed restore, reopen Air XR and select **Restore Oculus**. If needed, select the active OpenXR runtime in Meta Quest Link settings. Close and restart games after changing runtimes.

## Star Citizen cannot find the Air

Check the most recent OpenXR entries in the selected environment’s `Game.log`. If the game still reports Oculus, confirm SteamVR is selected and restart the game. Verify VR Support separately for LIVE and PTU.

With 64-bit Python 3 and a default Star Citizen LIVE installation, run `python tools/check_openxr.py` to test headset detection through the game’s OpenXR loader. Add `--steam` for a process-only SteamVR comparison. The diagnostic creates an OpenXR instance and queries the headset. It does not launch the game or verify rendering.

## Manual registration and removal

**Register Air.cmd** runs the probe and asks for confirmation before registering the current folder. **Remove Air.cmd** unregisters this folder. Both use SteamVR’s own `vrpathreg.exe`. Neither changes the OpenXR default.

Before moving or removing the checkout, exit games and SteamVR, turn XR off and close the panel. If registration remains, run **Remove Air.cmd** before moving the directory.

## Maintainer diagnostics

- `.\air-check.exe --test` runs synthetic tracking tests and loads the driver DLL.
- `& ".\Air XR.exe" --test` runs the hardware-free panel checks. The rendered test panel uses simulated values.
- `& ".\Air XR.exe" --live-test` samples live tracking for four seconds and writes a short report under `build`.
- `.\TestRuntime.exe` is a manual integration test. It requires Oculus as the original default and administrator approval, temporarily changes the system-wide runtime, then restores it. Close VR applications first. The build never runs this test.
