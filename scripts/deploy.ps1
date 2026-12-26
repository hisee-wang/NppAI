
param(
    [string]$NotepadPlusPlusDir = "$env:ProgramFiles\Notepad++",
    [string]$MsysRoot = "C:\msys64"
)

$ErrorActionPreference = "Stop"

# =========================================================
# NppAI Deployment
# Recursive MinGW-w64 DLL dependency collection
# =========================================================

$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

$BuildDir = Join-Path $Root "build\bin"
$BuildDll = Join-Path $BuildDir "NppAI.dll"
$LoaderDll = Join-Path $BuildDir "WebView2Loader.dll"
$WebDir = Join-Path $Root "web"

$Dest = Join-Path $NotepadPlusPlusDir "plugins\NppAI"

$UcrtBin = Join-Path $MsysRoot "ucrt64\bin"
$Objdump = Join-Path $UcrtBin "objdump.exe"

# ---------------------------------------------------------
# 1. Validate build files and toolchain
# ---------------------------------------------------------

if (!(Test-Path $BuildDll)) {
    throw "NppAI.dll not found: $BuildDll"
}

if (!(Test-Path $LoaderDll)) {
    throw "WebView2Loader.dll not found: $LoaderDll"
}

if (!(Test-Path $Objdump)) {
    throw "MinGW objdump not found: $Objdump"
}

if (!(Test-Path $UcrtBin)) {
    throw "MSYS2 UCRT64 bin not found: $UcrtBin"
}

New-Item -ItemType Directory -Force -Path $Dest | Out-Null

Write-Host ""
Write-Host "===== NppAI Deployment =====" -ForegroundColor Cyan
Write-Host "Source : $BuildDir"
Write-Host "Target : $Dest"
Write-Host "MSYS2  : $UcrtBin"

# ---------------------------------------------------------
# 2. Copy main plugin files
# ---------------------------------------------------------

Copy-Item $BuildDll $Dest -Force
Copy-Item $LoaderDll $Dest -Force

if (!(Test-Path $WebDir)) {
    throw "Web resources not found: $WebDir"
}

Copy-Item $WebDir (Join-Path $Dest "web") -Recurse -Force

# ---------------------------------------------------------
# 2.1 Download the official Mozilla CA bundle for libcurl
# ---------------------------------------------------------

$CaBundle = Join-Path $Dest "cacert.pem"
$CaBundleUrl = "https://curl.se/ca/cacert.pem"

Write-Host ""
Write-Host "===== Downloading TLS CA bundle =====" -ForegroundColor Cyan
Write-Host "URL    : $CaBundleUrl"
Write-Host "Target : $CaBundle"

try {
    Invoke-WebRequest -Uri $CaBundleUrl -OutFile $CaBundle -UseBasicParsing
} catch {
    throw "Failed to download the official CA bundle from $CaBundleUrl. Details: $($_.Exception.Message)"
}

if (!(Test-Path $CaBundle)) {
    throw "CA bundle download did not create the expected file: $CaBundle"
}

$CaInfo = Get-Item $CaBundle
if ($CaInfo.Length -lt 100KB) {
    Remove-Item $CaBundle -Force -ErrorAction SilentlyContinue
    throw "Downloaded cacert.pem is unexpectedly small ($($CaInfo.Length) bytes). Deployment aborted."
}

$HasPemCertificate = Select-String -LiteralPath $CaBundle `
    -Pattern "-----BEGIN CERTIFICATE-----" -SimpleMatch -Quiet -ErrorAction Stop
if (!$HasPemCertificate) {
    Remove-Item $CaBundle -Force -ErrorAction SilentlyContinue
    throw "Downloaded cacert.pem does not look like a PEM certificate bundle. Deployment aborted."
}

Write-Host "CA bundle downloaded: $($CaInfo.Length) bytes" -ForegroundColor Green

Write-Host ""
Write-Host "Main plugin files and TLS CA bundle copied."

# ---------------------------------------------------------
# 3. Windows system DLL exclusions
# ---------------------------------------------------------

$SystemDlls = @(
    "kernel32.dll",
    "kernelbase.dll",
    "ntdll.dll",
    "user32.dll",
    "gdi32.dll",
    "gdi32full.dll",
    "advapi32.dll",
    "shell32.dll",
    "shlwapi.dll",
    "ole32.dll",
    "oleaut32.dll",
    "combase.dll",
    "comctl32.dll",
    "uuid.dll",
    "ws2_32.dll",
    "wininet.dll",
    "winhttp.dll",
    "bcrypt.dll",
    "bcryptprimitives.dll",
    "crypt32.dll",
    "secur32.dll",
    "rpcrt4.dll",
    "imm32.dll",
    "version.dll",
    "msvcrt.dll",
    "ucrtbase.dll",
    "vcruntime140.dll",
    "vcruntime140_1.dll",
    "msvcp140.dll",
    "msvcp_win.dll",
    "dbghelp.dll",
    "dwmapi.dll",
    "d3d11.dll",
    "dxgi.dll",
    "dcomp.dll",
    "dwrite.dll",
    "propsys.dll",
    "setupapi.dll",
    "iphlpapi.dll",
    "dnsapi.dll",
    "normaliz.dll",
    "winmm.dll",
    "userenv.dll",
    "shcore.dll",
    "cfgmgr32.dll",
    "powrprof.dll",
    "wtsapi32.dll",
    "psapi.dll",
    "comdlg32.dll",
    "wldap32.dll",
    "wsock32.dll"
)

# ---------------------------------------------------------
# 4. Recursive dependency collector
# ---------------------------------------------------------

$Queue = New-Object System.Collections.Queue
$Visited = @{}
$Copied = @{}

$Queue.Enqueue($BuildDll)
$Queue.Enqueue($LoaderDll)

$SystemCount = 0

Write-Host ""
Write-Host "===== Analyzing DLL dependencies =====" -ForegroundColor Cyan

while ($Queue.Count -gt 0) {

    $Current = [string]$Queue.Dequeue()

    $CurrentName = [System.IO.Path]::GetFileName($Current)
    $CurrentKey = $CurrentName.ToLowerInvariant()

    if ($Visited.ContainsKey($CurrentKey)) {
        continue
    }

    $Visited[$CurrentKey] = $true

    Write-Host ""
    Write-Host "Analyzing: $CurrentName" -ForegroundColor Yellow

    # -----------------------------------------------------
    # Verify x64 architecture
    # -----------------------------------------------------

    $formatOutput = & $Objdump -f $Current 2>&1

    if ($LASTEXITCODE -ne 0) {
        throw "Cannot inspect architecture: $Current"
    }

    $formatText = $formatOutput -join "`n"

    if ($formatText -notmatch "pei-x86-64") {
        throw "Non-x64 DLL detected: $Current"
    }

    # -----------------------------------------------------
    # Read PE import table
    # -----------------------------------------------------

    $output = & $Objdump -p $Current 2>&1

    if ($LASTEXITCODE -ne 0) {
        throw "objdump failed: $Current"
    }

    $text = $output -join "`n"

    $matches = [regex]::Matches(
        $text,
        '(?im)^\s*DLL Name:\s*(\S+)\s*$'
    )

    foreach ($match in $matches) {

        $DllName = $match.Groups[1].Value.Trim()
        $DllKey = $DllName.ToLowerInvariant()

        # Ignore Windows API sets
        if ($DllKey -match '^(api-ms-win-|ext-ms-win-)') {
            $SystemCount++
            continue
        }

        # Ignore known Windows system DLLs
        if ($SystemDlls -contains $DllKey) {
            $SystemCount++
            continue
        }

        # Already processed
        if ($Visited.ContainsKey($DllKey)) {
            continue
        }

        if ($Copied.ContainsKey($DllKey)) {
            continue
        }

        # Locate dependency in UCRT64
        $Source = Join-Path $UcrtBin $DllName
        
        # First: check MSYS2 runtime directory
        if (!(Test-Path $Source)) {
        
            # Second: check Windows native system directory
            $WindowsSystemDll = Join-Path `
                "$env:WINDIR\System32" `
                $DllName
        
            if (Test-Path $WindowsSystemDll) {
                Write-Host "  - Windows system DLL: $DllName" -ForegroundColor DarkGray
                $SystemCount++
                continue
            }
        

            # Third: unresolved dependency
            throw (
                "Missing dependency: $DllName`n" +
                "Required by : $CurrentName`n" +
                "MSYS2 path  : $UcrtBin`n" +
                "Windows path: $WindowsSystemDll`n" +
                "Deployment aborted."
            )

        }


        # Verify dependency architecture
        $depFormat = & $Objdump -f $Source 2>&1

        if ($LASTEXITCODE -ne 0 -or
            ($depFormat -join "`n") -notmatch "pei-x86-64") {

            throw "Invalid or non-x64 dependency: $Source"
        }

        # Copy dependency
        Copy-Item $Source $Dest -Force

        $Copied[$DllKey] = $Source

        Write-Host "  + $DllName" -ForegroundColor Green

        # Analyze its dependencies recursively
        $Queue.Enqueue($Source)
    }
}

# ---------------------------------------------------------
# 5. Final dependency verification
# ---------------------------------------------------------

Write-Host ""
Write-Host "===== Dependency verification =====" -ForegroundColor Cyan

foreach ($name in $Copied.Keys) {

    $file = Join-Path $Dest $name

    if (!(Test-Path $file)) {
        throw "Missing deployed DLL: $name"
    }
}

# Verify main DLLs
foreach ($name in @("NppAI.dll", "WebView2Loader.dll", "cacert.pem")) {

    $file = Join-Path $Dest $name

    if (!(Test-Path $file)) {
        throw "Missing plugin file: $name"
    }
}

# ---------------------------------------------------------
# 6. Deployment summary
# ---------------------------------------------------------

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host " NppAI Deployment Successful" -ForegroundColor Green
Write-Host "========================================" -ForegroundColor Cyan

Write-Host "Plugin DLLs : 2"
Write-Host "TLS CA bundle: cacert.pem"
Write-Host "Runtime DLLs: $($Copied.Count)"
Write-Host "System DLLs : $SystemCount"
Write-Host "Target      : $Dest"

Write-Host ""
Write-Host "Runtime dependencies:"

foreach ($name in ($Copied.Keys | Sort-Object)) {
    Write-Host "  $name"
}

Write-Host ""
Write-Host "NppAI deployment completed." -ForegroundColor Green
