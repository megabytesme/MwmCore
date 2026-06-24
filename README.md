# MwmCore

`MwmCore` is a native extraction of the CoMaps MWM reader, feature indexer, downloader helpers, search, and routing stack
for use from [UWPMapBox](https://github.com/megabytesme/UWPMapBox).

The project is meant to be consumed as a native dependency. It does not include the CoMaps UI, renderer/drape runtime, or
editor/OSM editing flow.

## What Is Included

- CoMaps `base`, `geometry`, `coding`, `platform`, `i18n`, `indexer`, `routing_common`, `storage`, `search`, `traffic`,
  `transit`, `kml`, and `routing`.
- UWP platform shims in `src/mwmcore_platform.cpp`, `src/mwmcore_http_client_uwp.cpp`, and
  `src/mwmcore_http_thread_uwp.cpp`.
- C ABI facade in `include/mwmcore/mwmcore.h`, `src/mwmcore_api.cpp`, `src/mwmcore_context.cpp`, and
  `src/mwmcore_download.cpp`.

## Build Dependencies

- Windows 10 SDK with UWP support.
- Visual Studio C++ toolchain with the Universal Windows Platform C++ workload/components.
- Visual C++ Runtime for UWP (`Microsoft.VCLibs`, version 14.x).
- CMake and Ninja. The examples below use the CMake and Ninja copies bundled with Visual Studio.
- A CoMaps checkout. By default CMake expects it at `C:\dev\cloned\CoMaps`; override with
  `-DCOMAPS_ROOT=C:\path\to\CoMaps`.

The commands below assume Visual Studio 2026 Community paths. Adjust `VsDevCmd.bat`, `cmake.exe`, and `ninja.exe` paths
for your installation.

## Runtime Resource Files

The core expects a resource directory containing the small CoMaps generated style/classifier, localization, and country
metadata files used by search, feature classification, routing, and map downloads:

- `classificator.txt`
- `types.txt`
- `visibility.txt`
- `colors.txt`
- `patterns.txt`
- `categories.txt`
- `categories_brands.txt`
- `subtypes.csv`
- `countries.txt`
- `countries_meta.txt`
- `packed_polygons.bin`
- `icudt75l.dat`
- `drules_proto.bin`
- `drules_proto_*.bin`
- `countries-strings\**\*`
- `categories-strings\**\*`
- `sound-strings\**\*`

These are small application resources, not the offline `.mwm` map files.

## Build

Use one build directory per architecture. The output `mwmcore.dll` is architecture-specific and must match the UWP app
package architecture.

### x64

```powershell
cmd.exe /s /c '"C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -app_platform=UWP >nul && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S C:\dev\cloned\MwmCore -B C:\dev\cloned\MwmCore\build-uwp-x64 -G Ninja -DCMAKE_MAKE_PROGRAM="C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" -DCMAKE_SYSTEM_NAME=WindowsStore -DCMAKE_SYSTEM_VERSION=10.0 -DCMAKE_BUILD_TYPE=Debug -DMWMCORE_BUILD_TOOLS=OFF'
cmd.exe /s /c '"C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -app_platform=UWP >nul && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build C:\dev\cloned\MwmCore\build-uwp-x64 --target mwmcore --parallel 8'
```

### x86

```powershell
cmd.exe /s /c '"C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x86 -host_arch=x64 -app_platform=UWP >nul && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S C:\dev\cloned\MwmCore -B C:\dev\cloned\MwmCore\build-uwp-x86 -G Ninja -DCMAKE_MAKE_PROGRAM="C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" -DCMAKE_SYSTEM_NAME=WindowsStore -DCMAKE_SYSTEM_VERSION=10.0 -DCMAKE_BUILD_TYPE=Debug -DMWMCORE_BUILD_TOOLS=OFF'
cmd.exe /s /c '"C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x86 -host_arch=x64 -app_platform=UWP >nul && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build C:\dev\cloned\MwmCore\build-uwp-x86 --target mwmcore --parallel 8'
```

### ARM64

```powershell
cmd.exe /s /c '"C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=arm64 -host_arch=x64 -app_platform=UWP >nul && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S C:\dev\cloned\MwmCore -B C:\dev\cloned\MwmCore\build-uwp-arm64 -G Ninja -DCMAKE_MAKE_PROGRAM="C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" -DCMAKE_SYSTEM_NAME=WindowsStore -DCMAKE_SYSTEM_VERSION=10.0 -DCMAKE_BUILD_TYPE=Debug -DMWMCORE_BUILD_TOOLS=OFF'
cmd.exe /s /c '"C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=arm64 -host_arch=x64 -app_platform=UWP >nul && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build C:\dev\cloned\MwmCore\build-uwp-arm64 --target mwmcore --parallel 8'
```

### ARM32

Visual Studio uses `arm` for ARM32:

```powershell
cmd.exe /s /c '"C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=arm -host_arch=x64 -app_platform=UWP >nul && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S C:\dev\cloned\MwmCore -B C:\dev\cloned\MwmCore\build-uwp-arm -G Ninja -DCMAKE_MAKE_PROGRAM="C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" -DCMAKE_SYSTEM_NAME=WindowsStore -DCMAKE_SYSTEM_VERSION=10.0 -DCMAKE_BUILD_TYPE=Debug -DMWMCORE_BUILD_TOOLS=OFF'
cmd.exe /s /c '"C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=arm -host_arch=x64 -app_platform=UWP >nul && "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build C:\dev\cloned\MwmCore\build-uwp-arm --target mwmcore --parallel 8'
```

## C# Integration Shape

Uses the architecture-matched `mwmcore.dll` from the relevant UWP build directory for
[UWPMapBox](https://github.com/megabytesme/UWPMapBox).

Minimal P/Invoke shape:

```csharp
[DllImport("mwmcore.dll", CallingConvention = CallingConvention.Cdecl)]
private static extern int mwmcore_set_paths(string resourceDir, string writableDir, string settingsDir);

[DllImport("mwmcore.dll", CallingConvention = CallingConvention.Cdecl)]
private static extern int mwmcore_load_classificator();

[DllImport("mwmcore.dll", CallingConvention = CallingConvention.Cdecl)]
private static extern int mwmcore_count_features(string mwmPath, out MwmCoreFeatureStats stats);
```
