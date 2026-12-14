param(
    [Parameter(Mandatory = $true)]
    [string]$Name,
    [switch]$Demo
)

$ErrorActionPreference = "Stop"
$RootDir    = Resolve-Path (Join-Path $PSScriptRoot "..")
$SubFolder  = if ($Demo) { "projects\Demos\$Name" } else { "projects\$Name" }
$ProjectDir = Join-Path $RootDir $SubFolder
$ShadersDir = Join-Path $ProjectDir "shaders"

if (Test-Path $ProjectDir) {
    Write-Error "Target '$Name' already exists at $ProjectDir"
    exit 1
}

New-Item -ItemType Directory -Force -Path $ShadersDir | Out-Null

$CamelBase = $Name.Substring(0, 1).ToLower() + $Name.Substring(1)
$AppType   = if ($Demo) { "${CamelBase}Demo_t" } else { "${CamelBase}App_t" }
$FileName  = if ($Demo) { "${CamelBase}Demo.cpp" } else { "${CamelBase}.cpp" }
$RegMacro  = if ($Demo) { "VIOLET_REGISTER_DEMO" } else { "VIOLET_REGISTER_PROJECT" }
$RelSource = ($SubFolder -replace '\\', '/') + "/$FileName"

$CppCode = @"
// =============================================================================
// $FileName - $Name Application Implementation
// =============================================================================
#include "engine.h"

namespace {

struct $AppType : public engineBase_t {
void onInit() override {}

void onUpdate( float dt ) override {}

void onRecord( VkCommandBuffer cmd ) override {
VkClearColorValue clearBlack  = { { 0.032f, 0.024f, 0.056f, 1.0f } };
VkImageSubresourceRange range = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_GENERAL, &clearBlack, 1, &range );
}

void onShutdown() override {}
};

} // namespace

$RegMacro( "$Name", "$Name description", "assets/folderIcon.png", $AppType, "$RelSource" );
"@

$CppCode | Set-Content -Path (Join-Path $ProjectDir $FileName) -Encoding UTF8
Write-Host "Created $SubFolder/$FileName"
Write-Host "Build and run with: .\scripts\build.ps1 $Name"
