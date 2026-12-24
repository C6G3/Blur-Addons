# Copies the plugin into your Blur folder, or takes it out again.
#
#   .\install.ps1                          into F:\Games\BLUR
#   .\install.ps1 -Game "D:\Games\Blur"    into another folder
#   .\install.ps1 -Remove                  takes it out; the folder with your cars stays
#
# Only the folders "scripts" and "addons" (for the cars) next to Blur.exe are touched. Your settings stay as they are.

param(
    [string]$Game = "F:\Games\BLUR",
    [switch]$Remove
)
$ErrorActionPreference = "Stop"

function Stop-With([string]$Message) {
    Write-Host $Message -ForegroundColor Red
    exit 1
}

# 32 or 64, for an .exe, .dll or .asi file. A 32-bit game can't load a 64-bit plugin.
function Get-Bits([string]$File) {
    $bytes = [IO.File]::ReadAllBytes($File)
    $header = [BitConverter]::ToInt32($bytes, 0x3C)
    if ([BitConverter]::ToUInt16($bytes, $header + 4) -eq 0x14C) { 32 } else { 64 }
}

if (-not (Test-Path (Join-Path $Game "Blur.exe"))) {
    Stop-With "There is no Blur.exe in $Game. Give the right folder with -Game."
}
if (Get-Process -Name Blur -ErrorAction SilentlyContinue) {
    Stop-With "Blur is running. Close it first."
}
$scripts = Join-Path $Game "scripts"
$cars = Join-Path $Game "addons"

if ($Remove) {
    foreach ($name in "BlurAddOns.asi", "BlurAddOns.ini", "BlurAddOns.log") {
        $file = Join-Path $scripts $name
        if (Test-Path $file) {
            Remove-Item $file
            Write-Host "removed  $file"
        }
    }
    if (Test-Path $cars) { Write-Host "kept     $cars (your cars; without the plugin the game doesn't look at them)" }
    exit 0
}

$source = Join-Path $PSScriptRoot "dist\scripts"
if (-not (Test-Path (Join-Path $source "BlurAddOns.asi"))) {
    Stop-With "There is nothing to install yet. Run .\build.ps1 first."
}
$loader = Join-Path $Game "dinput8.dll"
if (-not (Test-Path $loader)) {
    Stop-With "Blur needs an ASI loader to load plugins. Take dinput8.dll out of Ultimate-ASI-Loader.zip (not the _x64 one) from https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases and put it next to Blur.exe."
}
if ((Get-Bits $loader) -ne 32) {
    Stop-With "$loader is 64-bit, but Blur is a 32-bit game. Get the Win32 one."
}
$console = Join-Path $scripts "BlurScriptHook.asi"
if ((Test-Path $console) -and [version](Get-Item $console).VersionInfo.FileVersionRaw -lt [version]"0.8") {
    Stop-With "$console is older than 0.8 and brings new cars in itself; both together don't work. Update it first: https://github.com/C6G3/BlurScriptHook/releases"
}

New-Item $scripts, $cars -ItemType Directory -Force | Out-Null
Copy-Item (Join-Path $source "BlurAddOns.asi") $scripts -Force
Write-Host "copied   $(Join-Path $scripts 'BlurAddOns.asi')"

$settings = Join-Path $scripts "BlurAddOns.ini"
if (Test-Path $settings) {
    Write-Host "kept     $settings"
}
else {
    Copy-Item (Join-Path $source "BlurAddOns.ini") $settings
    Write-Host "copied   $settings"
}
Write-Host "`nPut cars into $cars and start Blur. scripts\BlurAddOns.log says what came along."
