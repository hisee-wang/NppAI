# NppAI V1.02 – Streaming reliability patch

This patch contains updated source files for the V1.02 reliability fix.

## Files
- `include/NppAI/AI/SSEParser.h`
- `src/AI/SSEParser.cpp`
- `src/AI/AIClient.cpp`
- `web/js/app.js`

## Logging
The existing `%LOCALAPPDATA%\NppAI\logs\webview.log` remains unchanged.
The AI client writes a separate `%LOCALAPPDATA%\NppAI\logs\ai-client.log`.
The AI log records request timing, HTTP status, libcurl result, received byte counts,
SSE event/chunk/content counts, parse errors and completion outcome. It deliberately
does not log API keys, request bodies, prompts, or response text.

## Important integration note
Apply these files to the matching paths in the current NppAI source tree. Keep the
current `AIClient.h`, `Common.h`, DockPanel and WebViewHost files unless separately
reviewing their changes. Build with the project's existing Windows x64 / MSYS2 UCRT64
workflow, then test successful streaming, an API error, a response with no content,
and cancellation. This source patch has not been compiled in a Windows toolchain here.
