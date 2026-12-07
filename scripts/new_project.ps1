param(
    [Parameter(Mandatory = $true)]
    [string]$Name
)

$ErrorActionPreference = "Stop"
$RootDir    = Resolve-Path (Join-Path $PSScriptRoot "..")
$ProjectDir = Join-Path $RootDir "projects\$Name"
$ShadersDir = Join-Path $ProjectDir "shaders"

if (Test-Path $ProjectDir) {
    Write-Error "Project '$Name' already exists at $ProjectDir"
    exit 1
}

New-Item -ItemType Directory -Force -Path $ShadersDir | Out-Null

$CamelName = $Name.Substring(0, 1).ToLower() + $Name.Substring(1) + "App_t"

$MainCpp = @"
// =============================================================================
// main.cpp - $Name Application Entry Point
// =============================================================================
#include "engine.h"
#include <SDL3/SDL_main.h>
#include <filesystem>

struct $CamelName : public engineBase_t {
	void onInit() override {}

	void onUpdate( float dt ) override {}

	void onRecord( VkCommandBuffer cmd ) override {
		VkClearColorValue clearBlack  = { { 0.0f, 0.0f, 0.0f, 1.0f } };
		VkImageSubresourceRange range = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_GENERAL, &clearBlack, 1, &range );
	}

	void onShutdown() override {}
};

int main( int argc, char* argv[] ) {
	std::filesystem::current_path( PROJECT_ROOT_DIR );
	$CamelName app;
	if ( !app.init( "$Name" ) ) return ( 1 );
	app.mainLoop();
	app.shutdown();
	return ( 0 );
}
"@

$MainCpp | Set-Content -Path (Join-Path $ProjectDir "main.cpp") -Encoding UTF8
Write-Host "Created project '$Name' at projects\$Name"
Write-Host "Run it with: .\scripts\build.ps1 $Name"
