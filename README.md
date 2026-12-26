# NppAI SSL CA bundle fix

This patch makes libcurl use the official Mozilla CA bundle shipped beside `NppAI.dll`.

## Files to replace

- `src/AI/AIClient.cpp`
- `include/NppAI/AI/AIClient.h`
- `scripts/deploy.ps1`

No changes are required in `WebViewHost.cpp` or `web/js/app.js` for this fix. The supplied versions were reviewed: the connection test already reports the callback result to the UI, and the host correctly invokes `AIClient::TestConnection`.

## Behavior

- `deploy.ps1` downloads `https://curl.se/ca/cacert.pem` into the staged plugin directory as `cacert.pem`.
- The deployment script validates that the file exists, is larger than 100 KB, and contains PEM certificate data.
- Both streaming chat and the connection test resolve `cacert.pem` relative to the loaded `NppAI.dll`, independent of the current working directory.
- TLS peer verification and hostname verification remain enabled. No insecure SSL bypass is introduced.

## Apply

Copy the three files into the corresponding paths in your repository, then run:

```powershell
git diff --check
git status
```

Commit and push:

```powershell
git add src/AI/AIClient.cpp include/NppAI/AI/AIClient.h scripts/deploy.ps1
git commit -m "Bundle CA certificates for libcurl TLS"
git push
```

GitHub Actions deployment should then include `cacert.pem` in the NppAI plugin folder and ZIP artifact.

## Important

The deployment job now needs outbound HTTPS access to `curl.se` when packaging. If that download fails, deployment deliberately fails instead of publishing a plugin package without its CA bundle.


## V1.01 UI refinements

- Built-in safe Markdown rendering; no external JS library required.
- Fixed horizontal overflow in chat messages; code blocks scroll independently.
- Added copy buttons to fenced code blocks.
- Updated About dialog version to 1.01.
