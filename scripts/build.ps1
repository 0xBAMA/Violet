param(
    [string]$Project = ""
)

$ErrorActionPreference = "Stop"
Set-Location (Resolve-Path (Join-Path $PSScriptRoot ".."))
$jobs = [Environment]::ProcessorCount

cmake -B build
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build build --config Debug --parallel $jobs -- /m:$jobs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if ($Project -ne "") {
    & ".\Violet.exe" $Project
} else {
    & ".\Violet.exe"
}
