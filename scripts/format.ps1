param(
    [string[]]$Paths = @("src", "projects", "shaders")
)

$ErrorActionPreference = "Stop"
Set-Location (Resolve-Path (Join-Path $PSScriptRoot ".."))

$env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" + [Environment]::GetEnvironmentVariable("Path", "User")
$candidates = @(
    "C:\Program Files\LLVM\bin\clang-format.exe",
    "C:\Program Files (x86)\LLVM\bin\clang-format.exe"
)
$candidates += Get-ChildItem "C:\Program Files\Microsoft Visual Studio", "$env:USERPROFILE\.vscode\extensions" -Filter "clang-format.exe" -Recurse -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch '\\ARM64\\' } |
    Select-Object -ExpandProperty FullName

$clangFormat = $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $clangFormat) {
    Write-Error "x64 clang-format.exe not found."
    exit 1
}

$nativeExt = @(".h", ".hpp", ".cpp")
$codeExt   = @("*.h", "*.hpp", "*.cpp", "*.glsl", "*.vert", "*.frag", "*.comp", "*.geom", "*.tesc", "*.tese", "*.rgen", "*.rchit", "*.rmiss", "*.rahit", "*.rint", "*.rcall", "*.task", "*.mesh")
$codeFiles = Get-ChildItem -Path $Paths -Recurse -Include $codeExt -File -ErrorAction SilentlyContinue

foreach ($f in $codeFiles) {
    if ($nativeExt -contains $f.Extension.ToLowerInvariant()) {
        & $clangFormat -i $f.FullName
    } else {
        $rawContent  = [IO.File]::ReadAllText($f.FullName)
        $assumedPath = Join-Path $f.DirectoryName "shader.cpp"
        $formatted   = $rawContent | & $clangFormat --assume-filename="$assumedPath"
        if ($LASTEXITCODE -eq 0 -and $null -ne $formatted) {
            [IO.File]::WriteAllLines($f.FullName, $formatted, [Text.UTF8Encoding]::new($false))
        }
    }
}

$cmakeFiles = @(if (Test-Path "CMakeLists.txt") { Get-Item "CMakeLists.txt" }) + (Get-ChildItem -Path @("src", "projects", "cmake") -Recurse -Include @("CMakeLists.txt", "*.cmake") -File -ErrorAction SilentlyContinue)

foreach ($cm in $cmakeFiles) {
    $out = [System.Collections.Generic.List[string]]::new()
    $indent = 0
    foreach ($raw in (Get-Content $cm.FullName)) {
        $line = $raw.Trim()
        if ($line -eq "") {
            $out.Add("")
            continue
        }
        if ($line -match '^(endif|endforeach|endwhile|endfunction|endmacro|else|elseif)\s*\(') {
            $indent = [Math]::Max(0, $indent - 1)
        }
        if ($line -match '^([A-Za-z_][A-Za-z0-9_]*)\s*\((.*)$') {
            $cmd  = $matches[1].ToLowerInvariant()
            $rest = $matches[2]
            $line = if ($rest -match '^\s*\)$') {
                "$cmd()"
            } elseif ($rest -match '^(.*)\)$') {
                "$cmd( $($matches[1].Trim()) )"
            } else {
                "$cmd( $($rest.Trim())"
            }
        } elseif ($line -eq ")") {
            $indent = [Math]::Max(0, $indent - 1)
        }
        $out.Add(("`t" * $indent) + $line)
        $opens  = ([regex]::Matches($line, '\(')).Count
        $closes = ([regex]::Matches($line, '\)')).Count
        if ($line -match '^(if|elseif|else|foreach|while|function|macro)\s*\(' -or $opens -gt $closes) {
            $indent++
        }
    }
    [IO.File]::WriteAllLines($cm.FullName, $out, [Text.UTF8Encoding]::new($false))
}

Write-Host "Formatted $($codeFiles.Count) C++/shader files and $($cmakeFiles.Count) CMake files."
