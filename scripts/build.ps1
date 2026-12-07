param(
    [string]$Project = "Demo"
)

$ErrorActionPreference = "Stop"
Set-Location (Resolve-Path (Join-Path $PSScriptRoot ".."))
cmake -B build
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build build --config Debug --parallel
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& ".\$Project.exe"
