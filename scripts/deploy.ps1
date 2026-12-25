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

# Copy UCRT64 runtime DLL dependencies reported by ldd.
$ldd = Join-Path $MsysRoot "usr\bin\ldd.exe"
$cygpath = Join-Path $MsysRoot "usr\bin\cygpath.exe"
if ((Test-Path $ldd) -and (Test-Path $cygpath)) {
  $deps = & $ldd $BuildDll 2>$null
  foreach ($line in $deps) {
    if ($line -match '(?:=>\s*)?((?:[A-Za-z]:\\|/)[^\s]+\.dll)') {
      $dep = $Matches[1]
      if ($dep.StartsWith('/')) { $dep = (& $cygpath -w $dep).Trim() }
      if ((Test-Path $dep) -and ((Split-Path $dep -Leaf) -notin @('KERNEL32.dll','USER32.dll','ADVAPI32.dll','SHELL32.dll','ole32.dll','comctl32.dll'))) {
        Copy-Item $dep $Dest -Force
      }
    }
  }
}
Write-Host "Installed NppAI to $Dest. Restart Notepad++ to load it." -ForegroundColor Green
