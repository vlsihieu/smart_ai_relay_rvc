param(
    [Parameter(Position = 0)]
    [string]$Demo = "list",
    [switch]$Flash,
    [switch]$Clean,
    [switch]$NoBuild
)

$ErrorActionPreference = "Stop"

$root       = Split-Path -Parent $PSScriptRoot
$configPath = Join-Path $root "src\applications\inc\r_app_config.h"
$debugDir   = Join-Path $root "Debug"

$demos = [ordered]@{
    "button"  = "APP_DEMO_BUTTON"
    "relay"   = "APP_DEMO_RELAY"
    "iopin"   = "APP_DEMO_IOPIN"
    "display" = "APP_DEMO_DISPLAY"
    "rtc"     = "APP_DEMO_RTC"
    "rs485"   = "APP_DEMO_RS485"
    "camera"  = "APP_DEMO_CAMERA"
    "wifi"    = "APP_DEMO_WIFI"
    "usb"     = "APP_DEMO_USB"
    "ui"      = "APP_DEMO_UI"
    "lcdtest" = "APP_DEMO_LCDTEST"
}

if ($Demo -eq "list" -or $Demo -eq "-h" -or $Demo -eq "--help") {
    Write-Host "Usage: .\scripts\demo.ps1 <demo> [-Flash] [-Clean] [-NoBuild]"
    Write-Host ""
    Write-Host "Selects one driver demo by updating APP_DEMO_SELECT in src\applications\inc\r_app_config.h,"
    Write-Host "then builds it (Debug\spi_ek_ra6m5_ep.hex). Add -Flash to program + reset with J-Link."
    Write-Host ""
    Write-Host "Demos:"
    $demos.Keys | ForEach-Object { Write-Host ("  {0,-8} -> {1}" -f $_, $demos[$_]) }
    exit 0
}

$key = $Demo.ToLowerInvariant()
if (-not $demos.Contains($key)) {
    Write-Host "Unknown demo '$Demo'. Valid: $($demos.Keys -join ', ')"
    exit 2
}
$macro = $demos[$key]

if (-not (Test-Path $configPath)) {
    throw "Config not found: $configPath"
}

# 1) Update the single APP_DEMO_SELECT define (keep the file UTF-8 without BOM).
$text = [System.IO.File]::ReadAllText($configPath, [System.Text.Encoding]::UTF8)
$pattern = "(?m)^(\s*#define\s+APP_DEMO_SELECT\s+)\S+"
if (-not [System.Text.RegularExpressions.Regex]::IsMatch($text, $pattern)) {
    throw "Could not find '#define APP_DEMO_SELECT ...' in $configPath"
}
$text = [System.Text.RegularExpressions.Regex]::Replace($text, $pattern, '${1}' + $macro)
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($configPath, $text, $utf8NoBom)
Write-Host "[demo] APP_DEMO_SELECT = $macro"

if ($NoBuild) {
    exit 0
}

# 2) Toolchain + make (same environment as the VS Code build task).
$gccBin = "C:\Users\hieuk\Documents\MCAL_Project\00_Compiler\GCC_102\bin"
$env:PATH = "$gccBin;C:\chocolatey\chocolatey\bin;$env:PATH"
$make = Get-Command make -ErrorAction SilentlyContinue
if (-not $make) {
    Write-Host "[demo] ERROR: make not found in PATH."
    exit 3
}

Push-Location $debugDir
try {
    if ($Clean) {
        & make clean
        if ($LASTEXITCODE -ne 0) {
            throw "make clean failed"
        }
    }
    & make all -j8
    if ($LASTEXITCODE -ne 0) {
        throw "make all failed"
    }
} finally {
    Pop-Location
}

$hex = Join-Path $debugDir "spi_ek_ra6m5_ep.hex"
Write-Host "[demo] Build OK: $hex"

# 3) Optional J-Link flash (same command as the VS Code flash task).
if ($Flash) {
    $jlink = "C:\Program Files\SEGGER\JLink_V924a\JLink.exe"
    if (-not (Test-Path $jlink)) {
        throw "J-Link not found: $jlink"
    }
    Push-Location $root
    try {
        & $jlink -device R7FA6M5BH -if SWD -speed 4000 -autoconnect 1 -CommandFile (Join-Path $root ".vscode\flash.jlink")
        if ($LASTEXITCODE -ne 0) {
            throw "J-Link flash failed"
        }
    } finally {
        Pop-Location
    }
    Write-Host "[demo] Flashed and reset."
}
