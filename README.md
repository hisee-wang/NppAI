# NppAI V1.0 — MinGW-w64 / UCRT64 development baseline

NppAI is a read-only AI assistant panel for Notepad++ x64. The intended UI is HTML/CSS/JavaScript hosted by Microsoft WebView2; native code handles the Notepad++ plugin ABI, editor context, model configuration, and OpenAI-compatible HTTP/SSE.

## Toolchain decision

This project targets **MSYS2 UCRT64 + MinGW-w64 GCC + CMake + Ninja** and is built from **Windows PowerShell**. Visual Studio IDE and MSVC are not required.

WebView2 is accessed through its COM interfaces. `WebView2Loader.dll` is loaded dynamically with `LoadLibraryW`/`GetProcAddress`; the MSVC-only `WebView2LoaderStatic.lib` is not linked. The WebView2 headers are still required.

## 1. Install the toolchain

Install [MSYS2](https://www.msys2.org/). Open **MSYS2 UCRT64** from the Start menu and run:

```bash
pacman -Syu
```

If MSYS2 asks to close the terminal, close it, reopen **MSYS2 UCRT64**, and run `pacman -Syu` again. Then install:

```bash
pacman -S --needed \
  mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja \
  mingw-w64-ucrt-x86_64-curl \
  mingw-w64-ucrt-x86_64-nlohmann-json \
  mingw-w64-ucrt-x86_64-pkgconf \
  git \
  unzip
```

The default MSYS2 installation path assumed by the scripts is `C:\msys64`. If yours differs, pass `-MsysRoot` to the scripts.

## 2. Download SDK headers and WebView2 loader

From Windows PowerShell, change to the NppAI project directory and run:

```powershell
.\scripts\setup.ps1 -DownloadSdk
```

The script retrieves:

- `PluginInterface.h`, `Notepad_plus_msgs.h`, and the official `DockingFeature/Docking.h` from the Notepad++ plugin template;
- `Scintilla.h` and `Sci_Position.h` from the Notepad++ source tree;
- `WebView2.h` and companion headers plus the x64 `WebView2Loader.dll` from the Microsoft.Web.WebView2 NuGet package.

Git and internet access are required for this one-time setup. The WebView2 Evergreen Runtime must also be installed on the target Windows machine.

## 3. Build from PowerShell

```powershell
.\scripts\build.ps1 -Config Release
```

Debug build:

```powershell
.\scripts\build.ps1 -Config Debug
```

Clean rebuild:

```powershell
.\scripts\build.ps1 -Config Release -Clean
```

Expected output:

```text
build\bin\NppAI.dll
build\bin\WebView2Loader.dll
build\bin\web\...
```

## 4. Deploy for testing

Close Notepad++ before deployment. Then run PowerShell as needed for the install location:

```powershell
.\scripts\deploy.ps1
```

Default destination:

```text
%ProgramFiles%\Notepad++\plugins\NppAI\
  NppAI.dll
  WebView2Loader.dll
  web\...
```

Restart Notepad++. The plugin should appear under **Plugins > NppAI** if the current source has successfully built and its plugin ABI headers match the installed Notepad++ version.

## Current implementation status — important

This is a toolchain migration and engineering baseline, **not yet a feature-complete V1.0 release**. In particular:

- The panel is registered with Notepad++'s Docking Manager using `NPPM_DMMREGASDCKDLG`, `NPPM_DMMSHOW`, and `NPPM_DMMHIDE`. The registration is performed after `NPPN_READY`; runtime behavior still needs verification on the target Notepad++ installation.
- The file picker and model CRUD settings UI are not complete. Model configuration can currently be edited in `%APPDATA%\NppAI\models.json`.
- `web/vendor/markdown-it.min.js` and `web/vendor/highlight.min.js` are placeholders/instructions, not bundled libraries yet. The UI falls back to escaped plain text until the libraries are supplied.
- WebView2 COM cleanup is initiated on `NPPN_SHUTDOWN`; asynchronous callback lifetime, cancellation, and full WebView2 lifecycle still require runtime testing in Notepad++.
- This environment cannot execute Windows GCC/MSYS2 or load a Windows plugin, so this source package has **not** been compiled or runtime-tested here. Do not assume a successful build until the local PowerShell build completes.

The editor integration is read-only: no code replacement or file writes are performed by the AI feature.

## Useful commands

```powershell
C:\msys64\ucrt64\bin\g++.exe --version
C:\msys64\ucrt64\bin\cmake.exe --version
C:\msys64\ucrt64\bin\ninja.exe --version
```

## References

- [MSYS2 UCRT64 environment](https://www.msys2.org/docs/environments/)
- [MinGW-w64 on MSYS2](https://www.mingw-w64.org/getting-started/msys2/)
- [Notepad++ plugin template](https://github.com/npp-plugins/plugintemplate)
- [Microsoft WebView2 SDK](https://www.nuget.org/packages/Microsoft.Web.WebView2)
- [WebView2 API reference](https://learn.microsoft.com/microsoft-edge/webview2/)
