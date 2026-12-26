param(
  [string]$NotepadPlusPlusDir = "$env:ProgramFiles\Notepad++",
  [string]$MsysRoot = "C:\msys64"
)
$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$BuildDll = Join-Path $Root "build\bin\NppAI.dll"
if (-not (Test-Path $BuildDll)) { throw "NppAI.dll not found. Run scripts/build.ps1 first." }
$Dest = Join-Path $NotepadPlusPlusDir "plugins\NppAI"
New-Item -ItemType Directory -Force -Path $Dest | Out-Null
Copy-Item $BuildDll (Join-Path $Dest "NppAI.dll") -Force
Copy-Item (Join-Path $Root "build\bin\WebView2Loader.dll") $Dest -Force
if (Test-Path (Join-Path $Root "build\bin\web")) { Copy-Item (Join-Path $Root "build\bin\web") $Dest -Recurse -Force }

# Copy only MSYS2 UCRT64 runtime DLL dependencies reported by ldd.
# Never copy Windows system DLLs (KERNEL32, USER32, ntdll, ucrtbase, etc.).
$ldd = Join-Path $MsysRoot "usr\bin\ldd.exe"
$cygpath = Join-Path $MsysRoot "usr\bin\cygpath.exe"
$ucrtBin = Join-Path $MsysRoot "ucrt64\bin"

if ((Test-Path $ldd) -and (Test-Path $cygpath) -and (Test-Path $ucrtBin)) {
  $ucrtRoot = [System.IO.Path]::GetFullPath($ucrtBin).TrimEnd([char]92) + [char]92
  $deps = & $ldd $BuildDll 2>$null

  foreach ($line in $deps) {
    if ($line -match '(?:=>\s*)?((?:[A-Za-z]:\\|/)[^\s]+\.dll)') {
      $dep = $Matches[1]
      if ($dep.StartsWith('/')) {
        $dep = (& $cygpath -w $dep).Trim()
      }

      if (Test-Path $dep) {
        $depFull = [System.IO.Path]::GetFullPath($dep)
        if ($depFull.StartsWith($ucrtRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
          Copy-Item $depFull $Dest -Force
        }
      }
    }
  }
}

# ---------------------------------------------------------
# Explicit MinGW runtime dependencies
# ---------------------------------------------------------

$requiredDlls = @(
    "libcurl-4.dll",
    "libwinpthread-1.dll"
)

foreach ($name in $requiredDlls) {

    $source = Join-Path $ucrtBin $name
    $target = Join-Path $Dest $name

    if (!(Test-Path $source)) {
        throw "Required runtime DLL not found: $source"
    }

    Copy-Item $source $target -Force

    Write-Host "Runtime dependency copied: $name"
}

# Verify required runtime DLLs
foreach ($name in $requiredDlls) {
    if (!(Test-Path (Join-Path $Dest $name))) {
        throw "Missing runtime dependency: $name"
    }
}

Write-Host "Runtime dependency verification passed."

Write-Host "Installed NppAI to $Dest. Restart Notepad++ to load it." -ForegroundColor Green
