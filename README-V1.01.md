# NppAI V1.01 — UI refinement patch

This is an overlay patch for the current NppAI Model Settings + SSL CA fix source.

## Included changes
- `web/js/app.js`: local Markdown renderer (headings, paragraphs, lists, blockquotes, inline formatting, links and fenced code); code-block copy button.
- `web/css/app.css`: responsive chat layout; prevent horizontal overflow in the message pane; only code blocks may scroll horizontally; clearer Markdown typography.
- `web/index.html`: remove references to absent third-party Markdown scripts.
- `src/Plugin.cpp`: About dialog version changed to `1.01`.
- `README.md`, `README-MODEL-SETTINGS.md`, `web/vendor/README.txt`: release notes and dependency documentation.
- `src/AI/AIClient.cpp`, `include/NppAI/AI/AIClient.h`, `scripts/deploy.ps1`: preserve the previous SSL CA bundle fix.

## Apply
Extract this ZIP into the root of your NppAI Git working directory and allow it to overwrite matching files. Then run:

```powershell
git status
git diff --check
git diff
git add web src/Plugin.cpp src/AI/AIClient.cpp include/NppAI/AI/AIClient.h scripts/deploy.ps1 README.md README-MODEL-SETTINGS.md
git commit -m "Polish Markdown chat UI for V1.01"
git push
```

No Node.js installation is required. The Markdown renderer is built into `web/js/app.js`; the plugin does not need to download JavaScript libraries at runtime.

## Validation
- `node --check web/js/app.js`: passed in the build environment.
- No Windows x64 C++ build has been run here; use GitHub Actions for the authoritative build.
