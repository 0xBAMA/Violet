// =============================================================================
// browserMode.h - Prescription Browser & Cross-Section Preview Mode
// =============================================================================
#ifndef BROWSERMODE_H
#define BROWSERMODE_H

#include "consoleUI.h"
#include "inputHandler.h"
#include "lens.h"
#include "lensUiHelpers.h"
#include "terminal.h"
#include "vk/bindlessRegistry.h"
#include "vk/pipelineManager.h"
#include "win98Gui.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fmt/format.h>
#include <string>
#include <vector>

struct alignas( 16 ) crossSectionUbo_t {
	glm::vec4 fitBounds{ -5.0f, 55.0f, 15.0f, 0.0f };
	glm::vec4 systemMeta{ 50.0f, 20.0f, 12.0f, 384.0f };
	gpuInterfaceDescription_t interfaces[ MAX_LENS_INTERFACES ]{};
};

struct browserMode_t {
	bool active = false;
	bool renderDirty = false;
	int selectedIdx = -1;
	int lastClickedIdx = -1;
	uint64_t lastClickMs = 0;
	int scrollOffset = 0;

	lens_t loadedLens;
	std::vector< std::filesystem::path > files;
	glm::ivec4 listBox{ 0, 0, 0, 0 };

	vulkanContext_t* vkCtx = nullptr;
	bindlessRegistry_t* bindless = nullptr;
	pipelineManager_t* pipes = nullptr;
	win98Manager_t* gui = nullptr;
	allocatedBuffer_t ubo{};
	allocatedImage_t previewImg{};
	uint32_t previewTexId = bindless::INVALID_HANDLE;
	uint32_t previewW = 512;
	uint32_t previewH = 384;

	void ensurePreviewSize( uint32_t reqW, uint32_t reqH ) {
		reqW = std::clamp( reqW, 128u, 2048u );
		reqH = std::clamp( reqH, 128u, 2048u );
		if ( reqW == previewW && reqH == previewH && previewImg.image != VK_NULL_HANDLE ) return;
		if ( !vkCtx || !bindless ) return;

		vkDeviceWaitIdle( vkCtx->device );
		if ( previewTexId != bindless::INVALID_HANDLE ) bindless->unregisterSampledImage( previewTexId );
		if ( previewImg.image != VK_NULL_HANDLE ) vkCtx->destroyImage( previewImg );

		previewW = reqW;
		previewH = reqH;
		previewImg = vkCtx->createImage( { previewW, previewH, 1 }, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "LensCrossSectionImg" );
		previewTexId = bindless->registerSampledImage( previewImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		if ( pipes ) {
			if ( auto* p = pipes->get( "LensCrossSection" ) ) p->rasterCfg.drawImage = &previewImg;
		}
		renderDirty = true;
	}

	void refreshFiles() {
		namespace fs = std::filesystem;
		files.clear();
		const fs::path dir = fs::path( PROJECT_ROOT_DIR ) / "projects" / "LensUtil" / "prescriptions";
		std::error_code ec;
		fs::create_directories( dir, ec );
		for ( const auto& e : fs::directory_iterator( dir, ec ) ) {
			if ( !e.is_regular_file( ec ) ) continue;
			std::string ext = e.path().extension().string();
			for ( char& c : ext )
				c = char( std::tolower( static_cast< unsigned char >( c ) ) );
			if ( ext == ".yaml" || ext == ".yml" ) files.push_back( e.path() );
		}
		std::sort( files.begin(), files.end() );
		scrollOffset = std::clamp( scrollOffset, 0, std::max( 0, int( files.size() ) - 1 ) );
	}

	void openSelectedPrescription() {
		if ( selectedIdx < 0 || selectedIdx >= int( files.size() ) ) return;
		if ( !loadedLens.loadYaml( files[ selectedIdx ] ) ) return;
		renderDirty = true;
		if ( auto* vw = gui->getWindow( "lensBrowserViewWin" ) ) {
			vw->title = fmt::format( "Lens Inspector - {}", loadedLens.name.empty() ? files[ selectedIdx ].filename().string() : loadedLens.name );
			vw->visible = true;
			gui->bringToFront( int( gui->windows.size() ) - 1 );
		}
		VIOLET_LOG( "Browser loaded -> {}", files[ selectedIdx ].filename().string() );
	}

	void init( vulkanContext_t& ctx, bindlessRegistry_t& reg, pipelineManager_t& pipelines, win98Manager_t& guiMgr ) {
		vkCtx = &ctx;
		bindless = &reg;
		pipes = &pipelines;
		gui = &guiMgr;

		ubo = vkCtx->createBuffer( sizeof( crossSectionUbo_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "LensCrossSectionUBO" );
		previewImg = vkCtx->createImage( { previewW, previewH, 1 }, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "LensCrossSectionImg" );
		previewTexId = bindless->registerSampledImage( previewImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );

		rasterConfig_t cfg{};
		cfg.name = "LensCrossSection";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/fullscreen.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/lensCrossSection.frag";
		cfg.drawImage = &previewImg;
		cfg.clearColor = true;
		cfg.depthTest = cfg.depthWrite = false;
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( crossSectionUbo_t ), 0, [ this ]() { return resource_t( ubo.buffer ); } } };
		cfg.dispatch = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
		pipelines.add( cfg );

		win98Window_t listWin{ "lensBrowserListWin", "Prescription Browser", 32, 40, 340, 460, false, false, true, false, 300, 280 };
		listWin.elements.push_back( { "btnBrowserLoad", "Load", "", win98ElemType_e::BUTTON } );
		listWin.elements.push_back( { "btnBrowserRefresh", "Refresh", "", win98ElemType_e::BUTTON } );
		listWin.customDraw = [ this ]( win98Manager_t& mgr, textLayer_t* lyr ) { drawListWindow( mgr, lyr ); };
		gui->addWindow( std::move( listWin ) );
		gui->bindButton( "lensBrowserListWin", "btnBrowserLoad", [ this ]() { openSelectedPrescription(); } );
		gui->bindButton( "lensBrowserListWin", "btnBrowserRefresh", [ this ]() { refreshFiles(); } );

		win98Window_t viewWin{ "lensBrowserViewWin", "Lens Prescription & Cross Section", 388, 40, 1160, 500, false, true, true, false, 960, 380 };
		viewWin.customDraw = [ this ]( win98Manager_t& mgr, textLayer_t* lyr ) { drawViewWindow( mgr, lyr ); };
		gui->addWindow( std::move( viewWin ) );
		refreshFiles();
	}

	void setActive( bool enable ) {
		active = enable;
		if ( !gui ) return;
		if ( auto* lw = gui->getWindow( "lensBrowserListWin" ) ) lw->visible = enable;
		if ( !enable ) {
			if ( auto* vw = gui->getWindow( "lensBrowserViewWin" ) ) vw->visible = false;
		} else {
			refreshFiles();
		}
	}

	void update( const inputHandler_t& input, bool consoleOpen ) {
		if ( !active || consoleOpen ) return;
		const ivec2 mp = input.getMousePos();
		if ( mp.x >= listBox.x && mp.x < listBox.x + listBox.z && mp.y >= listBox.y && mp.y < listBox.y + listBox.w ) {
			const float wy = input.getMouseWheel().y;
			if ( std::abs( wy ) > 0.01f ) {
				const int maxOff = std::max( 0, int( files.size() ) - std::max( 1, listBox.w / 16 - 1 ) );
				scrollOffset = std::clamp( scrollOffset - int( std::round( wy * 2.0f ) ), 0, maxOff );
			}
			if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING ) {
				const int row = ( mp.y - listBox.y ) / 16 - 1, idx = scrollOffset + row;
				if ( row >= 0 && idx >= 0 && idx < int( files.size() ) ) {
					const uint64_t now = SDL_GetTicks();
					const bool dbl = ( idx == lastClickedIdx ) && ( ( now - lastClickMs ) <= 380u );
					selectedIdx = lastClickedIdx = idx;
					lastClickMs = now;
					if ( dbl ) openSelectedPrescription();
				}
			}
		}
	}

	void drawListWindow( win98Manager_t& mgr, textLayer_t* lyr ) {
		auto* w = mgr.getWindow( "lensBrowserListWin" );
		if ( !w || !lyr ) return;
		const int startRow = 6, boxX = w->x + 16, boxY = w->y + 8 + startRow * 16, boxW = w->w - 32, boxH = std::max( 64, ( w->y + w->h - 14 ) - boxY );
		listBox = { boxX, boxY, boxW, boxH };
		mgr.pushQuad( float( boxX ), float( boxY ), float( boxW ), float( boxH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 40u );
		lyr->writeString( { 2, uint32_t( startRow ) }, fmt::format( "Prescriptions ({}) [Wheel/DblClick]:", files.size() ), { 165, 200, 245 } );
		if ( files.empty() ) {
			lyr->writeString( { 2, uint32_t( startRow + 1 ) }, "no prescription files found", { 160, 165, 185 } );
			return;
		}
		for ( int r = 0; ( r + 1 ) < std::max( 2, boxH / 16 ) && ( scrollOffset + r ) < int( files.size() ); ++r ) {
			const int idx = scrollOffset + r;
			const bool isSel = ( idx == selectedIdx );
			if ( isSel ) mgr.pushQuad( float( boxX + 3 ), float( boxY + ( r + 1 ) * 16 ), float( boxW - 6 ), 16.0f, { 0.16f, 0.28f, 0.56f, 1.0f }, 0u, w->basePickId + 41u + uint32_t( r ) );
			lyr->writeString( { 2, uint32_t( startRow + r + 1 ) }, files[ idx ].filename().string(), isSel ? glm::ivec3{ 255, 255, 255 } : glm::ivec3{ 215, 225, 240 } );
		}
	}

	void drawViewWindow( win98Manager_t& mgr, textLayer_t* lyr ) {
		auto* w = mgr.getWindow( "lensBrowserViewWin" );
		if ( !w || !lyr ) return;

		const int leftX = w->x + 14;
		const int leftW = 696;
		const int rightX = leftX + leftW + 10;
		const int rightW = std::max( 180, ( w->x + w->w - 14 ) - rightX );

		// High-contrast dark banner for File & Label metadata
		const int hdrY = w->y + 8 + 2 * 16 - 3;
		mgr.pushQuad( float( leftX ), float( hdrY ), float( w->w - 28 ), 22.0f, { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 49u );
		const std::string fnStr = ( selectedIdx >= 0 && selectedIdx < int( files.size() ) ) ? files[ selectedIdx ].filename().string() : "<none>";
		const std::string lblStr = loadedLens.name.empty() ? "<unnamed>" : loadedLens.name;
		lyr->writeString( { 2, 2 }, fmt::format( "File: {}  |  Label: {}", fnStr, lblStr ), { 235, 228, 255 } );

		const int topRow = 4;
		const int bodyY = w->y + 8 + topRow * 16;
		const int bodyH = std::max( 260, ( w->y + w->h - 14 ) - bodyY );
		const int statsH = 220;
		const int tableH = std::max( 96, bodyH - statsH - 8 );
		const int statsY = bodyY + tableH + 8;
		const int statsRow = ( statsY - ( w->y + 8 ) + 15 ) / 16;

		drawLensTableBox( mgr, lyr, loadedLens, leftX, bodyY, leftW, tableH, topRow, 2, -1, w->basePickId + 50u );
		drawLensStatsBox( mgr, lyr, loadedLens, w->x, leftX, statsY, leftW, statsH, uint32_t( statsRow ), w->basePickId + 70u );

		mgr.pushQuad( float( rightX ), float( bodyY ), float( rightW ), float( bodyH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 80u );
		if ( previewTexId != bindless::INVALID_HANDLE ) {
			mgr.quads.push_back( { { float( rightX + 3 ), float( bodyY + 3 ), float( rightW - 6 ), float( bodyH - 6 ) }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 6u, w->basePickId + 81u, 3u, previewTexId } } );
		}
	}
	void render( VkCommandBuffer cmd, pipelineManager_t& pipelines, VkDevice device, descriptorAllocator_t& alloc, VkImage targetDraw, uint32_t seed, uint32_t frame ) {
		if ( gui ) {
			if ( auto* vw = gui->getWindow( "lensBrowserViewWin" ); vw && vw->visible ) {
				const int bodyY = vw->y + 8 + 4 * 16, bodyH = std::max( 120, ( vw->y + vw->h - 14 ) - bodyY );
				const int rightW = std::max( 180, ( vw->x + vw->w - 14 ) - ( vw->x + 14 + 696 + 10 ) );
				ensurePreviewSize( uint32_t( std::max( 128, rightW - 6 ) ), uint32_t( std::max( 128, bodyH - 6 ) ) );
			}
		}
		if ( renderDirty && ubo.info.pMappedData ) {
			const gpuLensDescription_t packed = loadedLens.packGpuDescription();
			const float paneAspect = float( previewW ) / float( std::max( 1u, previewH ) );
			const float sysLen = std::max( 10.0f, packed.totalSystemThickness );
			const float reqHalfY = std::max( { 8.0f, packed.maxSemiAperture * 1.35f, packed.filmSize.y * 0.65f } );
			const float spanX = std::max( sysLen + 2.0f * std::max( 6.0f, sysLen * 0.12f ), reqHalfY * 2.0f * paneAspect );
			const float halfY = spanX * 0.5f / paneAspect;
			const float centerX = sysLen * 0.5f;

			crossSectionUbo_t data{};
			data.fitBounds = glm::vec4( centerX - spanX * 0.5f, centerX + spanX * 0.5f, halfY, packed.numElements );
			data.systemMeta = glm::vec4( packed.totalSystemThickness, packed.maxSemiAperture, std::max( 4.0f, packed.filmSize.y * 0.5f ), float( previewH ) );
			std::memcpy( data.interfaces, packed.interfaces, sizeof( data.interfaces ) );
			std::memcpy( ubo.info.pMappedData, &data, sizeof( data ) );

			if ( auto* pipe = pipelines.get( "LensCrossSection" ) ) pipe->invoke( cmd, device, alloc, seed, frame );
			vk::transitionImage( cmd, previewImg, VK_IMAGE_LAYOUT_GENERAL );
			renderDirty = false;
		}
		VkClearColorValue clr{ { 0.045f, 0.052f, 0.078f, 1.0f } };
		VkImageSubresourceRange rng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, targetDraw, VK_IMAGE_LAYOUT_GENERAL, &clr, 1, &rng );
	}

	void shutdown() {
		if ( previewTexId != bindless::INVALID_HANDLE && bindless ) bindless->unregisterSampledImage( previewTexId );
		if ( vkCtx && previewImg.image != VK_NULL_HANDLE ) vkCtx->destroyImage( previewImg );
		if ( vkCtx && ubo.buffer != VK_NULL_HANDLE ) vkCtx->destroyBuffer( ubo );
	}
};

#endif
