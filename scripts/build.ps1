param(
    [string]$Project = "Demo"
)

$ErrorActionPreference = "Stop"
Set-Location (Resolve-Path (Join-Path $PSScriptRoot ".."))
$jobs = [Environment]::ProcessorCount

cmake -B build
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build build --config Debug --parallel $jobs -- /m:$jobs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& ".\$Project.exe"
