# NppAI — Windows Installation Guide

## 1. Before you install

NppAI is a 64-bit Notepad++ plugin for Windows. You need:

- Windows x64.
- Notepad++ 64-bit.
- Microsoft Edge WebView2 Runtime (Evergreen).
- Access to an OpenAI-compatible AI API, plus its API key and model identifier.

WebView2 Runtime is a separate Microsoft component. Some Windows installations already have it; if NppAI reports that WebView2 cannot initialize, install the Evergreen Runtime from:

https://developer.microsoft.com/microsoft-edge/webview2/

Choose the Evergreen Standalone Installer or Evergreen Bootstrapper for x64.

You do not need to install Node.js, MSYS2, MinGW, CMake or a C++ compiler to use the prebuilt release package.

## 2. Install the plugin

1. Exit Notepad++ completely.
2. Download `NppAI-Windows-x64.zip` from the project's GitHub Releases page.
3. Extract the archive.
4. Copy the extracted `NppAI` folder into Notepad++'s `plugins` folder.

Typical path:

`C:\Program Files\Notepad++\plugins\NppAI\`

The folder should contain `NppAI.dll`, `WebView2Loader.dll`, the required runtime DLLs, `cacert.pem`, and the `web` resources directory. Keep the complete folder structure; do not copy only the main DLL.

5. Start Notepad++.
6. Open **Plugins → NppAI → Model Settings...** and configure:
   - A display name.
   - API base URL (use the base URL expected by your provider).
   - API key.
   - Model identifier.
7. Use the connection-test function, save the model, then choose **Plugins → NppAI → Show NppAI**.

## 3. Upgrade

1. Close Notepad++ completely.
2. Replace `plugins\NppAI` with the new release's `NppAI` folder.
3. Start Notepad++ and verify the version in **Plugins → NppAI → About NppAI**.

Model settings and logs are stored in the user's AppData directories, not in the plugin folder. A normal plugin-folder replacement should preserve them. Do not delete these directories during an upgrade.

## 4. Configuration and logs

Model configuration:

`%APPDATA%\NppAI\models.json`

This file contains provider/model settings and currently stores the API key locally. Protect it as a credential file. Do not attach it to public bug reports.

Logs:

- `%LOCALAPPDATA%\NppAI\logs\webview.log` — WebView2 and UI lifecycle diagnostics.
- `%LOCALAPPDATA%\NppAI\logs\ai-client.log` — API request, HTTP, streaming and error diagnostics.

Redact personal information before sharing logs.

## 5. Troubleshooting

### NppAI menu is missing

- Confirm Notepad++ is 64-bit.
- Confirm the directory is `Notepad++\plugins\NppAI\NppAI.dll`.
- Ensure there is not an accidental extra nested `NppAI\NppAI` directory.
- Restart Notepad++.

### Panel opens but is blank / WebView2 initialization fails

- Install or repair Microsoft Edge WebView2 Evergreen Runtime (x64).
- Restart Notepad++.
- Inspect `webview.log`.

### SSL CA certificate error

- Confirm `cacert.pem` is present beside `NppAI.dll`.
- Re-extract the complete release ZIP.
- Inspect `ai-client.log`.

### API authentication or request failure

- Check the API base URL, key and model identifier.
- Confirm that the provider implements the OpenAI-compatible chat-completions API.
- Inspect the HTTP status and diagnostic details in `ai-client.log`.
- Do not publish your API key.

## 6. Uninstall

1. Close Notepad++.
2. Delete the `plugins\NppAI` directory.
3. Optionally remove user configuration and logs if you also want to erase NppAI's local data:
   - `%APPDATA%\NppAI`
   - `%LOCALAPPDATA%\NppAI`

The user-data directories are intentionally not removed by simply replacing or deleting the plugin folder.
