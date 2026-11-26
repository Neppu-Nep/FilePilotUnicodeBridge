# FilePilot Unicode Bridge

> [!IMPORTANT]
> **Unofficial third-party modification.** This project is independent of File Pilot and its developers.
>
> **Primarily developed with AI.** AI did most of the implementation. The code was reviewed and cleaned up by hand, but some details may still be hard to follow, especially how the byte patterns and offsets were identified. Build the bridge yourself and use it at your own risk. It loads third-party code into File Pilot.

FilePilot Unicode Bridge helps File Pilot display and rename Unicode filenames. It uses Windows fonts to fill in missing characters and keeps clicks, selections, and deletion aligned with the text you see.

## Before and after

| Stock File Pilot | With Unicode Bridge |
| --- | --- |
| ![Stock File Pilot shows question marks and boxes in the sample filenames](docs/images/stock-files.png) | ![The bridge displays the same filenames in Arabic, Chinese, Hindi, Hebrew, Japanese, and Korean](docs/images/patched-files.png) |
| ![Stock version footer with build date](docs/images/stock-version.png) | ![Version footer with the + Unicode marker](docs/images/patched-version.png) |

## Compatibility

The bridge requires Windows 10 or 11 with **Direct3D** selected as File Pilot’s renderer.

| File Pilot version | Status with Direct3D selected |
| --- | --- |
| 0.8.5 | Supported |
| 0.8.4 | Supported |
| 0.8.3 | Supported |
| 0.8.2 | Supported |
| 0.8.1 | Supported |
| 0.7.1 Insider | Untested. No public executable linked in the [release notes](https://filepilot.tech/starlog/2026-03-16-v0.7.1). |
| 0.7.0 and earlier | Unsupported. These builds lack the Direct3D 11 entry point the bridge uses. |

## Build

Download and extract a **64-bit MinGW-w64 GCC** toolchain. Add the folder containing `g++.exe` to your user `PATH`. [MinGW-w64 toolchain downloads](https://www.mingw-w64.org/downloads/)

Open a new terminal in the repository root and run:

```powershell
.\build.cmd
```

The build writes the DLL to `build\dwmapi.dll` inside the repository.

## Install

1. Close File Pilot.
2. Copy the DLL you built beside `FPilot.exe`, usually in `%LOCALAPPDATA%\Voidstar\FilePilot`.
3. Start File Pilot with Direct3D selected. Open the main menu and look for **`+ Unicode`** beside the version.

To uninstall, close File Pilot and remove the bridge DLL from that folder.

## Test rendering

After installing the bridge, open [the test fixtures folder](tests/fixtures/) in File Pilot. Check that the sample filenames display correctly in the file list and the rename field.

## Performance and known limits

The bridge uses extra memory to cache Unicode text layouts and images. Local testing showed a small increase in resource use, with no noticeable slowdown during normal use. The impact can vary with hardware, settings, and the filenames in a folder.

Testing covered common use cases and a limited set of settings. If you find a combination that causes a problem, open an issue with your File Pilot and Windows versions, any settings you changed, and the steps to reproduce it. For a text rendering or editing issue, include an example filename if you can share one.

## Optional settings

To override a default, copy the example beside `FPilot.exe` as `unicode.ini` and edit the values under `[UnicodeBridge]`. [Example configuration](unicode.example.ini)

| Setting | Default | Purpose |
| --- | --- | --- |
| `FontFamily` | `Segoe UI` | First font the bridge tries. Windows can fall back to another installed font for missing characters. |
| `CacheKiB` | `4096` | Target size for cached text images, in KiB (4 MiB by default). Raise it if you scroll back and forth through long lists of Unicode filenames and the bridge keeps redrawing the same text images. Lower it to reduce memory use, at the cost of recreating images more often. |
| `LayoutLimit` | `512` | Maximum number of cached text layouts. A layout records where each character shape goes and how much space the text needs. Raise it if you regularly revisit folders with many distinct Unicode filenames, so the bridge can reuse more of that layout work. Lower it to keep fewer layouts in memory. |
| `LogStartup` | `0` | Set to `1` to record whether the bridge installed its text hooks or why startup stopped. The result goes to `unicode-bridge.log` beside the DLL. |

Read the [technical writeup](TECHNICAL.md) for the rendering, editing, and compatibility details.
