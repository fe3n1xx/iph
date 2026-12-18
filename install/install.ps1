# Run as Administrator in PowerShell: .\install.ps1
$ErrorActionPreference = "Stop"
Set-Location "$PSScriptRoot\..\compiler"

Write-Host "========================================"
Write-Host "  IPH Compiler Windows Installer"
Write-Host "========================================"

Write-Host "[1/4] Checking dependencies (CMake & GCC/MinGW)..."
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    winget install -e --id Kitware.CMake --accept-package-agreements --accept-source-agreements
}
if (-not (Get-Command gcc -ErrorAction SilentlyContinue)) {
    winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT --accept-package-agreements --accept-source-agreements
}

# Refresh PATH in current session
$env:Path = [System.Environment]::GetEnvironmentVariable("Path","Machine") + ";" + [System.Environment]::GetEnvironmentVariable("Path","User")

Write-Host "[2/4] Building iphc.exe with CMake + MinGW..."
cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --clean-first

$InstallDir = "C:\Program Files\iphc"
Write-Host "[3/4] Installing to $InstallDir..."
cmake --install build --prefix $InstallDir

Write-Host "[4/4] Adding $InstallDir\bin to System PATH..."
$MachinePath = [Environment]::GetEnvironmentVariable("Path", "Machine")
if ($MachinePath -notlike "*$InstallDir\bin*") {
    [Environment]::SetEnvironmentVariable("Path", "$MachinePath;$InstallDir\bin", "Machine")
}

Write-Host "========================================"
Write-Host "  Success! Restart your terminal and run 'iphc'."
Write-Host "========================================"
