# Air XR

Air XR turns the original XREAL Air glasses into a seated, three-axis SteamVR headset on Windows x64. It reads the glasses’ USB motion sensor, sends orientation to SteamVR and uses a 3840 × 1080 extended desktop for stereo output. OpenXR games can use the headset through the SteamVR runtime.

**Experimental.** The original Air and Star Citizen motivated this project. It tracks yaw, pitch and roll. It cannot track leaning, walking or motion controllers. Use a gamepad, keyboard, mouse or flight controls. The software is independent of XREAL, Valve, Meta and Roberts Space Industries.

<p align="center">
  <img src="docs/air-xr.png" width="440" alt="Air XR control panel showing stereo mode, recenter and pitch controls, the expanded gyro graph and Star Citizen launch controls">
  <br>
  <em>Air XR with the gyro panel expanded. Connection status and motion readings are simulated.</em>
</p>

## Before you start

- Original XREAL Air with USB ID `3318:0424`. Other models have not been validated.
- A cable or adapter that carries both video and USB data. A picture alone does not confirm sensor access.
- SteamVR installed on Windows x64. Use an extended desktop with your monitor as the primary display.
- For building, install Visual Studio 2022 or later with **Desktop development with C++**, a Windows SDK and .NET Framework 4.8. The build uses MSVC and the .NET Framework C# compiler.

**OpenXR changes affect other games.** Air XR supports an existing SteamVR default or a temporary switch from Oculus at the standard installation paths. The temporary switch uses a separate administrator prompt for `AirRuntime.exe`. It changes the system-wide **64-bit** OpenXR runtime until you restore it or close the panel. Read [runtime behavior and recovery](docs/troubleshooting.md#runtime-recovery) before using it.

## Build and run

Download and extract the source or clone the repository. Choose a stable directory because SteamVR registers the driver by absolute path. Close Air XR and SteamVR before rebuilding in a directory already in use.

From PowerShell in the project root, run

```powershell
.\build.cmd
& ".\Air XR.exe"
```

The build includes hardware-free tests. It leaves the app, native bridge, runtime helper and driver together in the checkout. Keep those files together.

1. Connect the Air. Select **Show gyro**, hold still for about two seconds and check that the angles follow your head.
2. With SteamVR closed, select **Turn XR on**. The app requests stereo mode and waits for Windows to detect the extended Air display before registering the driver. If the display is already set up, use **Use SteamVR** when offered.
3. Select **Start SteamVR**. Hold still during calibration. Confirm **Default · SteamVR** and **Air tracking live** before opening a game.
4. Face forward through the glasses and press **F8**, or choose **Recenter** and face forward during the three-second countdown.
5. When finished, exit the game and SteamVR, then choose **Turn XR off**. This restores a temporary runtime change, unregisters the Air driver and requests desktop mode. Closing the panel alone restores the runtime and leaves registration and display mode intact.

### Star Citizen

With the game closed, open RSI Launcher and go to **Settings → Games → LIVE or PTU → VR Support**. Enable VR for the environment you use, then launch the game. Restart the game after switching runtimes. The **RSI via SteamVR** button is optional and expects the default RSI Launcher location. See [RSI’s VR instructions](https://support.robertsspaceindustries.com/hc/en-us/articles/38295587926295-Enabling-Virtual-Reality-VR-in-Star-Citizen).

## Controls

| Control | Effect |
| --- | --- |
| Show gyro | Live angles, rotation rates and a short graph. With SteamVR closed this is a USB preview. |
| F8 | Immediately centers yaw, pitch and roll in the running driver. |
| Recenter | Centers after three seconds. With SteamVR closed this affects the preview only. |
| Up 2° / Down 2° | Adjusts view pitch without changing heading. Reset, recenter or restart SteamVR to clear the adjustment. |
| Restore Oculus | Ends a temporary runtime switch without changing the display or driver registration. |

Gravity sets the initial horizon. Yaw can drift. The driver assumes a 64 mm IPD, approximately 46° diagonal field of view, a 1.20 m raw eye height and no software lens distortion. These values are not individually calibrated.

## Development

| Path | Contents |
| --- | --- |
| [src/app](src/app) | WPF panel, runtime session and elevated restoration helper |
| [src/native](src/native) | HID transport, tracking math, shared telemetry, native bridge and SteamVR driver |
| [xrealair](xrealair) | SteamVR driver manifest and default settings |
| [tools](tools) | Sensor, pose, OpenXR and runtime diagnostics |
| [vendor/openvr](vendor/openvr) | Valve OpenVR v2.5.1 headers and license |

Run `build.cmd` for a complete build, `build.cmd panel` for the UI after a full build, or `build.cmd pose` for the pose diagnostic. The [Windows workflow](.github/workflows/build.yml) compiles the code and checks driver metadata. Tests cover simulated sensor reports, startup tilt, recentering, driver loading, WPF rendering and isolated shared memory. Actual USB, display, UAC and game behavior need hardware testing.

For diagnostics, manual registration and uninstall steps see [Troubleshooting](docs/troubleshooting.md). When reporting a problem, include your glasses model, Windows version, display mode, active runtime and relevant redacted log lines. Omit account names, device serials and room configuration files.

## License and credits

Air XR is licensed under [Apache-2.0](LICENSE). Valve’s OpenVR headers retain their [separate license](vendor/openvr/LICENSE). Include that license with binary distributions.

The [OpenVR driver documentation](https://github.com/ValveSoftware/openvr/blob/master/docs/Driver_API_Documentation.md) describes the driver interface. The Air USB protocol and axis conventions were checked against [ar-drivers-rs by Alex Badics and contributors](https://github.com/badicsalex/ar-drivers-rs/blob/56bfa489ab697706ea95b36c2e43c5ca15d6a263/src/nreal_air.rs).
