# NppAI for Notepad++

  NppAI is an AI assistant plugin for Notepad++.

  ## Features
  - OpenAI-compatible API support.
  - DeepSeek API integration.
  - Multiple model configuration and switching.
  - Streaming AI responses.
  - Markdown rendering, including tables and code blocks.
  - Code block copy support.
  - Selected text and current document context.
  - WebView2-based chat interface.
  - Automatic SSL CA certificate deployment.

<img width="1200" height="auto" alt="image" src="https://github.com/user-attachments/assets/a105b0e4-91f3-443b-b1b7-252d377f6d2a" />

<img width="1200" height="auto" alt="image" src="https://github.com/user-attachments/assets/867f59d0-0fe8-49c8-afe2-f96e79e3e8be" />


## Requirements
- Windows x64
- Notepad++ 64-bit
- Microsoft Edge WebView2 Runtime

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
1. Download `NppAI-Windows-x64.zip`.
2. Extract the `NppAI` folder.
3. Copy it into the Notepad++ `plugins` directory.
4. Restart Notepad++.
5. Configure your AI model under Plugins → NppAI → Model settings.

## Important

The deployment job now needs outbound HTTPS access to `curl.se` when packaging. If that download fails, deployment deliberately fails instead of publishing a plugin package without its CA bundle.


## V1.01 UI refinements

- Built-in safe Markdown rendering; no external JS library required.
- Fixed horizontal overflow in chat messages; code blocks scroll independently.
- Added copy buttons to fenced code blocks.
- Updated About dialog version to 1.01.
