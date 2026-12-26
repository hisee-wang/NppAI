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

<img width="1920" height="1032" alt="image" src="https://github.com/user-attachments/assets/f8b7dbf1-eebc-4b7b-9f1c-31aaf47d159c" />
<img width="284" height="754" alt="image" src="https://github.com/user-attachments/assets/89ad9711-8307-4ca0-950a-00fa25f20f94" />
<img width="348" height="754" alt="image" src="https://github.com/user-attachments/assets/366ad5df-4c77-41df-8c34-74494a7db50b" />
<img width="284" height="754" alt="image" src="https://github.com/user-attachments/assets/6d396bc1-ec97-46b9-bf45-2611fabc92b3" />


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
