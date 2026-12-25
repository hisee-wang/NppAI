param(
  [switch]$DownloadSdk,
  [string]$MsysRoot = "C:\msys64"
)
$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$NppDir = Join-Path $Root "third_party\npp"
$WebViewDir = Join-Path $Root "third_party\webview2"

if (-not $DownloadSdk) {
  Write-Host "Use -DownloadSdk to download the Notepad++ and WebView2 headers." -ForegroundColor Yellow
  exit 0
}

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
  throw "Git was not found. Install Git for Windows first."
}
New-Item -ItemType Directory -Force -Path $NppDir, $WebViewDir | Out-Null

$temp = Join-Path $env:TEMP "NppAI-sdk-setup"
if (Test-Path $temp) { Remove-Item $temp -Recurse -Force }
New-Item -ItemType Directory -Force -Path $temp | Out-Null

Write-Host "Downloading official Notepad++ plugin template headers..."
git clone --depth 1 https://github.com/npp-plugins/plugintemplate.git (Join-Path $temp "plugintemplate")
if ($LASTEXITCODE -ne 0) { throw "Failed to clone the official plugin template." }
Write-Host "Downloading Notepad++ source headers..."
git clone --depth 1 https://github.com/notepad-plus-plus/notepad-plus-plus.git (Join-Path $temp "notepad-plus-plus")
if ($LASTEXITCODE -ne 0) { throw "Failed to clone the Notepad++ source tree." }

$templateSrc = Join-Path $temp "plugintemplate\src"
$nppSource = Join-Path $temp "notepad-plus-plus"
foreach ($name in @("PluginInterface.h", "Notepad_plus_msgs.h")) {
  $file = Get-ChildItem $templateSrc -Filter $name -Recurse | Select-Object -First 1
  if (-not $file) { throw "Could not locate $name in the official plugin template." }
  Copy-Item $file.FullName (Join-Path $NppDir $name) -Force
}

# Docking.h is part of the official plugin template's DockingFeature.
# Keep the upstream header intact: its structure layout must match Notepad++.
$dockingHeader = Join-Path $templateSrc "DockingFeature\Docking.h"
if (-not (Test-Path $dockingHeader)) {
  throw "Could not locate DockingFeature\Docking.h in the official plugin template."
}
Copy-Item $dockingHeader (Join-Path $NppDir "Docking.h") -Force
Write-Host "Copied official Docking.h"
foreach ($name in @("Scintilla.h", "Sci_Position.h")) {
  $file = Get-ChildItem (Join-Path $nppSource "scintilla\include") -Filter $name -Recurse | Select-Object -First 1
  if (-not $file) { throw "Could not locate $name in the Notepad++ source tree." }
  Copy-Item $file.FullName (Join-Path $NppDir $name) -Force
}

Write-Host "Downloading Microsoft.Web.WebView2 NuGet package..."

Write-Host "Downloading Microsoft.Web.WebView2 NuGet package..."

$nugetZip = Join-Path $temp "webview2.nupkg"

Invoke-WebRequest `
    -Uri "https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2" `
    -OutFile $nugetZip

if (!(Test-Path $nugetZip) -or (Get-Item $nugetZip).Length -eq 0) {
    throw "WebView2 NuGet package download failed."
}

# NuGet .nupkg is a ZIP archive.
# Windows PowerShell Expand-Archive requires .zip extension.
$zipForExpand = Join-Path $temp "webview2.zip"

Copy-Item $nugetZip $zipForExpand -Force

$extract = Join-Path $temp "webview2"

Expand-Archive `
    -LiteralPath $zipForExpand `
    -DestinationPath $extract `
    -Force

Write-Host "WebView2 NuGet package extracted successfully."

$include = Join-Path $extract "build\native\include"
if (-not (Test-Path (Join-Path $include "WebView2.h"))) { throw "WebView2.h not found in the NuGet package." }
New-Item -ItemType Directory -Force -Path (Join-Path $WebViewDir "include") | Out-Null
Copy-Item (Join-Path $include "*") (Join-Path $WebViewDir "include") -Recurse -Force
$loader = Get-ChildItem $extract -Filter "WebView2Loader.dll" -Recurse | Where-Object { $_.FullName -match "win-x64|x64" } | Select-Object -First 1
if (-not $loader) { $loader = Get-ChildItem $extract -Filter "WebView2Loader.dll" -Recurse | Select-Object -First 1 }
if (-not $loader) { throw "WebView2Loader.dll was not found in the NuGet package." }
New-Item -ItemType Directory -Force -Path (Join-Path $WebViewDir "x64") | Out-Null
Copy-Item $loader.FullName (Join-Path $WebViewDir "x64\WebView2Loader.dll") -Force

Write-Host "SDK setup completed." -ForegroundColor Green
Write-Host "Notepad++ headers: $NppDir"
Write-Host "WebView2 headers:  $WebViewDir\include"
Write-Host "WebView2 loader:   $WebViewDir\x64\WebView2Loader.dll"
