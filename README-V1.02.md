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
