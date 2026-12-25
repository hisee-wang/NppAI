# NppAI architecture and current status

## Build platform

- Windows x64
- MSYS2 UCRT64 / MinGW-w64 GCC
- CMake + Ninja
- Windows PowerShell build and deployment scripts
- WebView2 COM interfaces with runtime `WebView2Loader.dll` loading (no MSVC import/static library)

## Components

- `Plugin`: Notepad++ exported plugin entry points and menu functions.
- `DockPanel`: creates the child HWND and registers it with the official Notepad++ Docking Manager API.
- `WebViewHost`: WebView2 COM initialization, message bridge, navigation and resize.
- `EditorContext`: read-only Scintilla selection/document extraction.
- `AIClient`: asynchronous libcurl chat-completions request with SSE parsing.
- `ConfigManager`: model list persisted under `%APPDATA%\NppAI\models.json`.
- `web`: chat UI; Markdown libraries are expected under `web/vendor`.

## Important implementation constraints

1. Do not block Notepad++'s UI thread with network operations.
2. All editor operations are read-only.
3. Do not expose arbitrary filesystem access to JavaScript.
4. Keep WebView2 COM calls on the Notepad++ UI thread / apartment.
5. Use the UCRT64 runtime consistently for all native dependencies.
6. WebView2 loader is loaded dynamically to avoid linking an MSVC `.lib` with MinGW GCC.

## Remaining milestones

1. Verify Docking Manager registration, panel restore behavior, and shutdown/lifetime behavior in Notepad++.
2. Finish WebView2 async initialization/error reporting and test the COM interfaces with UCRT64 GCC.
3. Add native file picker and model CRUD/settings UI.
4. Vendor pinned Markdown and syntax-highlighting libraries.
5. Test local Qwen/Ollama and remote OpenAI-compatible endpoints, streaming, cancellation and Unicode.
6. Produce a reproducible install package and verify on x64 Notepad++.


## Notepad++ Docking Panel

NppAI creates a child HWND and registers it with the Notepad++ Docking Manager via
`NPPM_DMMREGASDCKDLG`. The registration data structure comes from the official
plugin template's `DockingFeature/Docking.h` and is downloaded by
`scripts/setup.ps1 -DownloadSdk` into `third_party/npp/Docking.h`.

The panel is registered after Notepad++ sends `NPPN_READY`, because `setInfo`
may run before the host has completed UI initialization. The panel is shown and
hidden only through `NPPM_DMMSHOW` and `NPPM_DMMHIDE`; calling `ShowWindow`
directly is not a substitute for Docking Manager registration. The `dlgID` is
the `FuncItem` index of the `Show NppAI` command (index 0), and `pszModuleName`
must be the plugin DLL filename `NppAI.dll`.
