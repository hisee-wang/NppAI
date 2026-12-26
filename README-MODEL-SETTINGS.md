# NppAI V1.01 — UI refinement release


This patch implements the first usable model-settings workflow for the supplied NppAI source snapshot.

## Files included

- `src/Plugin.cpp`: routes the Notepad++ Model Settings menu item to the WebView settings dialog.
- `src/UI/DockPanel.cpp`, `include/NppAI/UI/DockPanel.h`: defer the menu-triggered settings request until the HTML page has completed navigation; marshal worker-thread test results back to the UI thread.
- `src/UI/WebViewHost.cpp`, `include/NppAI/UI/WebViewHost.h`: handle model CRUD, active model selection, config-path reporting, and asynchronous connection-test requests.
- `src/AI/AIClient.cpp`, `include/NppAI/AI/AIClient.h`: add an asynchronous OpenAI-compatible chat-completions connection test.
- `src/Config/ConfigManager.cpp`: keep the active model index correct when deleting an earlier model.
- `web/index.html`, `web/css/app.css`, `web/js/app.js`: add the model settings dialog and UI workflow.
- `CMakeLists.txt`: included as the supplied build configuration; no build-system dependency was added.

## Install into the repository

Copy the included directory tree over the matching paths in your NppAI repository. Then run:

```powershell
node --check .\web\js\app.js
git status
git diff --check
git diff
```

Commit and push:

```powershell
git add src/Plugin.cpp src/UI/DockPanel.cpp src/UI/WebViewHost.cpp `
  include/NppAI/UI/DockPanel.h include/NppAI/UI/WebViewHost.h `
  src/AI/AIClient.cpp include/NppAI/AI/AIClient.h `
  src/Config/ConfigManager.cpp web/index.html web/css/app.css web/js/app.js

git commit -m "Implement model settings and connection testing"
git push
```

## Model configuration

The configuration file remains at `%APPDATA%\NppAI\models.json`. Existing JSON fields remain compatible:
`name`, `base_url`, `api_key`, `model`, `temperature`, `max_tokens`, and `active_model`.

API keys are currently stored as plaintext in this local JSON file, matching the existing ConfigManager format. The settings form masks the key while editing, but this is not encryption. Windows DPAPI protection can be added in a follow-up without changing the model UI.

## Connection test behavior

The test sends a short non-streaming `POST /chat/completions` request with `max_tokens=8` and a simple prompt. This validates the endpoint, credentials, model name, and actual inference path. Some providers may bill a small amount for this test request.

## Validation status

- JavaScript syntax checked with `node --check`.
- C++ source reviewed for matching declarations, braces, and message flow.
- A Windows x64 MSYS2/UCRT64 build has not been run in this environment. GitHub Actions remains the authoritative compiler check.
