# NppAI for Notepad++

**NppAI** is an AI assistant plugin for **Notepad++ (Windows x64)**. It brings an AI chat panel into the editor and supports OpenAI-compatible chat-completions APIs, including DeepSeek.

<img width="1200" height="auto" alt="image" src="https://github.com/user-attachments/assets/a105b0e4-91f3-443b-b1b7-252d377f6d2a" />

<img width="1200" height="auto" alt="image" src="https://github.com/user-attachments/assets/867f59d0-0fe8-49c8-afe2-f96e79e3e8be" />

## Features

<<<<<<< HEAD
=======
- Configure multiple AI models and switch between them.
- Stream AI responses in real time.
- Include selected text and current-document context.
- Render Markdown, including tables and fenced code blocks.
- Copy code blocks and complete AI responses.
- Regenerate the latest assistant response.
- Configure and test model connections from the plugin UI.
- Keep model configuration and diagnostic logs outside the plugin installation directory.

>>>>>>> 7f7b7a1 (Prepare NppAI V1.02 release)
## Requirements

- Windows x64.
- Notepad++ 64-bit.
- Microsoft Edge WebView2 Runtime (Evergreen). Install it if it is not already present.
- An API endpoint and API key for an OpenAI-compatible chat-completions service.

The release package includes the plugin's required MinGW runtime DLL dependencies and `cacert.pem`. Users do **not** need to install MSYS2 or a compiler.

Based on the current NppAI architecture, the main dependencies are as follows.

| Component | Requires User Installation | Description |
| --- | --- | --- |
| Windows 10/11 x64 | Yes | Runtime environment |
| Notepad++ 64-bit | Yes | Version 8.9.x or later is recommended |
| Microsoft Edge WebView2 Runtime | Yes | Provides the AI chat window |
| MSYS2 Runtime | No | Required DLLs should be deployed with the plugin |
| libcurl and related DLLs | No | Should be provided by the installer |
| OpenSSL runtime libraries | No | Should be provided by the installer |
| cacert.pem | No | Should be provided by the installer |

**Pay special attention to the WebView2 Runtime.**

This is the most important external dependency. Many Windows 10/11 computers already have it preinstalled, but you cannot assume all users do.

Official download:

[Microsoft Edge WebView2 Runtime Official Download](https://developer.microsoft.com/en-us/microsoft-edge/webview2/?utm_source=chatgpt.com)

It is recommended that users install the Evergreen Standalone Installer (x64).

## **User Data Storage Locations**

Stores configuration such as model names, API addresses, and API Keys.

```plaintext
%APPDATA%\NppAI\
    models.json
```

Stores runtime diagnostic logs.

```plaintext
%LOCALAPPDATA%\NppAI\logs\
    webview.log
    ai-client.log
```

## Installation

1. Close Notepad++.
2. Download the `NppAI-Windows-x64.zip` asset from the [GitHub Releases](https://github.com/hisee-wang/NppAI/releases) page.
3. Extract the archive. It should contain an `NppAI` plugin folder.
4. Copy that folder into the Notepad++ `plugins` directory. A typical installation path is:
   `C:\Program Files\Notepad++\plugins\NppAI\`
5. Start Notepad++. Open **Plugins → NppAI → Model Settings...** and configure the provider, API base URL, API key and model name.
6. Open **Plugins → NppAI → Show NppAI** to start chatting.

If Windows denies permission when copying under `C:\Program Files`, approve the administrator prompt.

## Upgrade

1. Close every Notepad++ process.
2. Back up the existing `plugins\NppAI` folder if desired.
3. Replace the plugin's `NppAI` folder with the one from the new release.
4. Restart Notepad++.

NppAI stores model configuration and logs outside the plugin directory. Replacing the plugin folder should therefore preserve these user files. Do not manually delete the user-data directories when upgrading.

## User data and logs

Model configuration:

`%APPDATA%\NppAI\models.json`

Diagnostic logs:

`%LOCALAPPDATA%\NppAI\logs\webview.log`

`%LOCALAPPDATA%\NppAI\logs\ai-client.log`

The model configuration currently contains the API key. Treat this file as sensitive and do not share it publicly.

## Troubleshooting

### The NppAI panel is blank or WebView2 fails to initialize

- Confirm that Microsoft Edge WebView2 Runtime (Evergreen) is installed.
- Restart Notepad++ after installing the runtime.
- Check `%LOCALAPPDATA%\NppAI\logs\webview.log`.

Official WebView2 download: https://developer.microsoft.com/microsoft-edge/webview2/

### TLS / SSL CA certificate errors

- Confirm that `cacert.pem` exists in the installed `plugins\NppAI` directory.
- Reinstall the complete release package rather than copying only `NppAI.dll`.
- Check `%LOCALAPPDATA%\NppAI\logs\ai-client.log`.

### AI request or API errors

- Verify the API base URL, API key and model name in Model Settings.
- Confirm that the provider supports the OpenAI-compatible `/chat/completions` endpoint.
- Check the HTTP status and request diagnostics in `ai-client.log`.
- Never post your API key or an unredacted `models.json` in an issue.

## Build from source

See the repository's build scripts and workflow. The supported build environment is Windows x64 with MSYS2 UCRT64, CMake and Ninja. End users installing the release ZIP do not need this toolchain.

## Project

- Repository: https://github.com/hisee-wang/NppAI
- Releases: https://github.com/hisee-wang/NppAI/releases
