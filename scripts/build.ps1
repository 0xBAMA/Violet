<# :
@echo off
# --------------------
# --- BASH SECTION ---
# --------------------
set -e
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"

cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
./Violet
exit $?
#>
# --------------------------
# --- POWERSHELL SECTION ---
# --------------------------
$ErrorActionPreference = "Stop"
$RootDir = Resolve-Path (Join-Path $PSScriptRoot "..")
Set-Location $RootDir

cmake -B build
cmake --build build --config Debug --parallel
.\Violet.exe
