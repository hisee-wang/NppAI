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


## V1.02 usability and request-correlation update

- Adds a request ID to each UI send operation and carries it through the native AI client, stream chunks, completion events, and AI-client log entries.
- Routes stream chunks and completion events through the same owned JSON message payload path used by DockPanel, with allocation/PostMessage failure diagnostics.
- Adds user-facing HTTP authentication, rate-limit/quota, and server-error explanations.
- Adds Copy full response and Regenerate controls to assistant messages. Regeneration removes the previous assistant turn before retrying the same user prompt/context.
- Adds textarea auto-growth and disables Send while a request is active; Stop is disabled while idle.

Log rotation remains intentionally out of scope for V1.02.


### V1.02 combined update notes

This source update also includes: single-active-request guarding, request-ID matching for stream chunks/completion and stop requests, clearer HTTP 401/403/429/5xx messages, WebView2 post-message HRESULT diagnostics, assistant full-response copy, regeneration of the latest user turn, and auto-growing input. Log rotation is not included.

Validation performed in the preparation environment: `node --check web/js/app.js` passed. A Windows x64/MSYS2 build and in-Notepad++ runtime regression test are still required before release.
