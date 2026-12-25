param(
  [ValidateSet("Debug", "Release")][string]$Config = "Release",
  [string]$MsysRoot = "C:\msys64",
  [switch]$Clean
)
$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Bin = Join-Path $MsysRoot "ucrt64\bin"
$env:Path = "$Bin;$MsysRoot\usr\bin;$env:Path"

foreach ($tool in @("g++.exe", "cmake.exe", "ninja.exe")) {
  if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
    throw "$tool not found. Install the MSYS2 UCRT64 packages and check MsysRoot."
  }
}
if (-not (Test-Path (Join-Path $Root "third_party\npp\PluginInterface.h")) -or
    -not (Test-Path (Join-Path $Root "third_party\npp\Docking.h")) -or
    -not (Test-Path (Join-Path $Root "third_party\webview2\include\WebView2.h"))) {
  throw "SDK headers are missing. Run: .\scripts\setup.ps1 -DownloadSdk"
}
$BuildDir = Join-Path $Root "build"
if ($Clean -and (Test-Path $BuildDir)) { Remove-Item $BuildDir -Recurse -Force }

$Gcc = Join-Path $Bin "gcc.exe"
$Gxx = Join-Path $Bin "g++.exe"
$NppSdk = Join-Path $Root "third_party\npp"
$WebViewHeaders = Join-Path $Root "third_party\webview2\include"
cmake -S $Root -B $BuildDir -G Ninja `
  "-DCMAKE_BUILD_TYPE=$Config" `
  "-DCMAKE_C_COMPILER=$Gcc" `
  "-DCMAKE_CXX_COMPILER=$Gxx" `
  "-DNPP_SDK_DIR=$NppSdk" `
  "-DWEBVIEW2_INCLUDE_DIR=$WebViewHeaders"
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)." }
cmake --build $BuildDir --parallel
if ($LASTEXITCODE -ne 0) { throw "NppAI build failed ($LASTEXITCODE)." }
Write-Host "Build output: $BuildDir\bin\NppAI.dll" -ForegroundColor Green
