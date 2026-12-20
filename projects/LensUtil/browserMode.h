// =============================================================================
// browserMode.h - Prescription Browser & Multi-Band Cross-Section Preview Mode
// =============================================================================
#ifndef BROWSERMODE_H
#define BROWSERMODE_H

#include "consoleUI.h"
#include "inputHandler.h"
#include "lens.h"
#include "lensUiHelpers.h"
#include "terminal.h"
#include "util/systemCompat.h"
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

static constexpr uint32_t MAX_LENS_GROUPS = 16u;
static constexpr uint32_t MAX_RAY_VERTS = 36u;

struct alignas( 16 ) crossSectionUbo_t {
	glm::vec4 fitBounds{ -5.0f, 55.0f, 15.0f, 200.0f };
	glm::vec4 systemMeta{ 50.0f, 20.0f, 12.0f, 0.0f };
	glm::vec4 chartMeta{ 0.0f, 0.02f, 512.0f, 512.0f };
	glm::vec4 iorAbbeRange{ 1.45f, 1.85f, 20.0f, 85.0f };
	glm::vec4 hoverMeta{ -1.0f, -1.0f, -1.0f, 0.0f };
	gpuInterfaceDescription_t interfaces[ MAX_LENS_INTERFACES ]{};
	gpuGroupDescription_t groups[ MAX_LENS_GROUPS ]{};
	glm::vec4 rayPoints[ MAX_RAY_VERTS ]{};
};

struct browserMode_t {
	static constexpr float CHART_BAND_PX = 88.0f;
	static constexpr float CHART_GAP_PX = 20.0f;

	bool active = false;
	bool renderDirty = false;
	int selectedIdx = -1;
	int lastClickedIdx = -1;
	uint64_t lastClickMs = 0;
	int scrollOffset = 0;
	float previewScrollY = 0.0f;

	float cachedMaxPower = 0.02f;
	float cachedMinIor = 1.45f;
	float cachedMaxIor = 1.85f;
	float cachedMinAbbe = 20.0f;
	float cachedMaxAbbe = 85.0f;

	lens_t* lens = nullptr;
	lensRowEditor_t* rowEditor = nullptr;
	int selectedTableRow = -1;
	int lastClickedTableRow = -1;
	uint64_t lastTableClickMs = 0;
	glm::ivec4 viewTableBox{ 0, 0, 0, 0 };
	std::vector< std::filesystem::path > files;
	glm::ivec4 listBox{ 0, 0, 0, 0 };
	glm::ivec4 previewBox{ 0, 0, 0, 0 };

	vulkanContext_t* vkCtx = nullptr;
	bindlessRegistry_t* bindless = nullptr;
	pipelineManager_t* pipes = nullptr;
	win98Manager_t* gui = nullptr;
	allocatedBuffer_t ubo{};
	allocatedImage_t previewImg{};
	allocatedImage_t previewPickImg{};
	allocatedBuffer_t previewPickStage{};
	ivec2 previewSamplePx{ -1, -1 };
	glm::vec2 previewMouseTexPx{ -1.0f, -1.0f };
	bool previewHovered = false;
	int hoveredGlassIface = -1;
	int lastRenderedHoverIface = -2;
	uint32_t previewTexId = bindless::INVALID_HANDLE;
	uint32_t previewPickTexId = bindless::INVALID_HANDLE;
	uint32_t previewW = 512;
	uint32_t previewH = 512;

	float computeContentHeight( float paneW ) const {
		if ( lens->interfaces.empty() ) return ( 384.0f );
		const auto packed = lens->packGpuDescription();
		const float sysLen = std::max( 10.0f, packed.totalSystemThickness );
		const float spanX = sysLen + 2.0f * std::max( 4.0f, sysLen * 0.06f );
		const float reqTopY = std::max( { 8.0f, packed.maxSemiAperture * 1.12f, packed.filmSize.y * 0.55f } );
		const float mmPerPx = spanX / std::max( 128.0f, paneW );
		const float axisPx = std::ceil( reqTopY / mmPerPx );
		return ( axisPx + 24.0f + 3.0f * CHART_BAND_PX + 2.0f * CHART_GAP_PX );
	}

	void ensurePreviewSize( uint32_t reqW, uint32_t reqH ) {
		reqW = std::clamp( reqW, 128u, 2048u );
		reqH = std::clamp( reqH, 128u, 2048u );
		if ( reqW == previewW && reqH == previewH && previewImg.image != VK_NULL_HANDLE ) return;
		if ( !vkCtx || !bindless ) return;

		vkDeviceWaitIdle( vkCtx->device );
		if ( previewTexId != bindless::INVALID_HANDLE ) {
			bindless->unregisterSampledImage( previewTexId );
			previewTexId = bindless::INVALID_HANDLE;
		}
		if ( previewPickTexId != bindless::INVALID_HANDLE ) {
			bindless->unregisterSampledImage( previewPickTexId );
			previewPickTexId = bindless::INVALID_HANDLE;
		}
		if ( previewImg.image != VK_NULL_HANDLE ) {
			vkCtx->destroyImage( previewImg );
			previewImg = {};
		}
		if ( previewPickImg.image != VK_NULL_HANDLE ) {
			vkCtx->destroyImage( previewPickImg );
			previewPickImg = {};
		}

		previewW = reqW;
		previewH = reqH;
		previewImg = vkCtx->createImage( { previewW, previewH, 1 }, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "LensCrossSectionImg" );
		previewPickImg = vkCtx->createImage( { previewW, previewH, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "LensCrossSectionPick" );
		previewTexId = bindless->registerSampledImage( previewImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		previewPickTexId = bindless->registerSampledImage( previewPickImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		if ( pipes ) {
			if ( auto* p = pipes->get( "LensCrossSection" ) ) {
				p->rasterCfg.drawImage = &previewImg;
				p->rasterCfg.pickImage = &previewPickImg;
			}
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
		if ( !lens->loadYaml( files[ selectedIdx ] ) ) return;
		previewScrollY = 0.0f;
		renderDirty = true;
		if ( auto* vw = gui->getWindow( "lensBrowserViewWin" ) ) {
			vw->title = fmt::format( "Lens Inspector - {}", lens->name.empty() ? files[ selectedIdx ].filename().string() : lens->name );
			vw->visible = true;
			gui->bringToFront( int( gui->windows.size() ) - 1 );
		}
		VIOLET_LOG( "Browser loaded -> {}", files[ selectedIdx ].filename().string() );
	}

	void saveNewPrescriptionYaml() {
		if ( !lens ) return;
		const std::tm ltm = agnosticLocaltime( std::time( nullptr ) );
		const std::string fname = fmt::format( "lens_{:04d}{:02d}{:02d}_{:02d}{:02d}{:02d}.yaml", ltm.tm_year + 1900, ltm.tm_mon + 1, ltm.tm_mday, ltm.tm_hour, ltm.tm_min, ltm.tm_sec );
		const std::filesystem::path outPath = std::filesystem::path( PROJECT_ROOT_DIR ) / "projects" / "LensUtil" / "prescriptions" / fname;
		if ( lens->saveYaml( outPath ) ) {
			refreshFiles();
			VIOLET_LOG( "Saved new YAML -> {}", fname );
		}
	}
	void init( vulkanContext_t& ctx, bindlessRegistry_t& reg, pipelineManager_t& pipelines, win98Manager_t& guiMgr, lens_t& sharedLens, lensRowEditor_t& editor ) {
		lens = &sharedLens;
		rowEditor = &editor;
		vkCtx = &ctx;
		bindless = &reg;
		pipes = &pipelines;
		gui = &guiMgr;

		ubo = vkCtx->createBuffer( sizeof( crossSectionUbo_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "LensCrossSectionUBO" );
		previewPickStage = vkCtx->createBuffer( 32, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU, "LensCrossSectionPickStage" );
		previewImg = vkCtx->createImage( { previewW, previewH, 1 }, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "LensCrossSectionImg" );
		previewPickImg = vkCtx->createImage( { previewW, previewH, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "LensCrossSectionPick" );
		previewTexId = bindless->registerSampledImage( previewImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		previewPickTexId = bindless->registerSampledImage( previewPickImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );

		rasterConfig_t cfg{};
		cfg.name = "LensCrossSection";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/fullscreen.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/lensCrossSection.frag";
		cfg.drawImage = &previewImg;
		cfg.pickImage = &previewPickImg;
		cfg.clearColor = true;
		cfg.depthTest = cfg.depthWrite = false;
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( crossSectionUbo_t ), 0, [ this ]() { return ( resource_t( ubo.buffer ) ); } } };
		cfg.dispatch = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
		pipelines.add( cfg );

		win98Window_t listWin{ "lensBrowserListWin", "Prescription Browser", 32, 40, 340, 460, false, false, true, false, 300, 280 };
		listWin.elements.push_back( { "btnBrowserLoad", "Load", "", win98ElemType_e::BUTTON } );
		listWin.elements.push_back( { "btnBrowserRefresh", "Refresh", "", win98ElemType_e::BUTTON } );
		listWin.elements.push_back( { "btnBrowserSaveNew", "Save New YAML", "", win98ElemType_e::BUTTON } );
		listWin.elements.push_back( { "btnGlassLegend", "Glass Color Legend", "", win98ElemType_e::BUTTON } );
		listWin.customDraw = [ this ]( win98Manager_t& mgr, textLayer_t* lyr ) { drawListWindow( mgr, lyr ); };
		gui->addWindow( std::move( listWin ) );
		gui->bindButton( "lensBrowserListWin", "btnBrowserLoad", [ this ]() { openSelectedPrescription(); } );
		gui->bindButton( "lensBrowserListWin", "btnBrowserRefresh", [ this ]() { refreshFiles(); } );
		gui->bindButton( "lensBrowserListWin", "btnBrowserSaveNew", [ this ]() { saveNewPrescriptionYaml(); } );

		win98Window_t viewWin{ "lensBrowserViewWin", "Lens Prescription & Cross Section", 388, 40, 1220, 620, false, true, true, false, 980, 400 };
		viewWin.customDraw = [ this ]( win98Manager_t& mgr, textLayer_t* lyr ) { drawViewWindow( mgr, lyr ); };
		gui->addWindow( std::move( viewWin ) );
		if ( gui->text ) {
			gui->text->registerFont( "lensTiny", PROJECT_ROOT_DIR "/assets/tinyFont.png" );
			gui->text->addLayer( "win98_lensTinyBg", "lensTiny", { 0, 0 }, 88 );
			gui->text->addLayer( "win98_lensTinyFg", "lensTiny", { 0, 0 }, 89 );
		}
		refreshFiles();
	}
	void setActive( bool enable ) {
		active = enable;
		if ( !gui ) return;
		if ( auto* lw = gui->getWindow( "lensBrowserListWin" ) ) lw->visible = enable;
		if ( !enable ) {
			if ( auto* vw = gui->getWindow( "lensBrowserViewWin" ) ) vw->visible = false;
			if ( gui->text ) {
				if ( auto* bg = gui->text->getLayer( "win98_lensTinyBg" ) ) bg->visible = false;
				if ( auto* fg = gui->text->getLayer( "win98_lensTinyFg" ) ) fg->visible = false;
			}
		} else {
			refreshFiles();
			renderDirty = true;
		}
	}

	void update( const inputHandler_t& input, bool consoleOpen ) {
		if ( !active || consoleOpen || !lens ) return;
		const ivec2 mp = input.getMousePos();
		if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING && mp.x >= viewTableBox.x && mp.x < viewTableBox.x + viewTableBox.z && mp.y >= viewTableBox.y && mp.y < viewTableBox.y + viewTableBox.w ) {
			const int row = ( mp.y - viewTableBox.y ) / 16 - 2;
			if ( row >= 0 && row < int( lens->interfaces.size() ) ) {
				const uint64_t now = SDL_GetTicks();
				const bool dbl = ( row == lastClickedTableRow ) && ( ( now - lastTableClickMs ) <= 380u );
				selectedTableRow = lastClickedTableRow = row;
				lastTableClickMs = now;
				if ( dbl && rowEditor ) rowEditor->openRow( row );
			}
		}
		const float wy = input.getMouseWheel().y;

		if ( mp.x >= listBox.x && mp.x < listBox.x + listBox.z && mp.y >= listBox.y && mp.y < listBox.y + listBox.w ) {
			if ( std::abs( wy ) > 0.01f ) {
				const int maxOff = std::max( 0, int( files.size() ) - std::max( 1, listBox.w / 16 - 1 ) );
				scrollOffset = std::clamp( scrollOffset - int( std::round( wy * 2.0f ) ), 0, maxOff );
			}
			if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING ) {
				const int row = ( mp.y - listBox.y ) / 16 - 1;
				const int idx = scrollOffset + row;
				if ( row >= 0 && idx >= 0 && idx < int( files.size() ) ) {
					const uint64_t now = SDL_GetTicks();
					const bool dbl = ( idx == lastClickedIdx ) && ( ( now - lastClickMs ) <= 380u );
					selectedIdx = lastClickedIdx = idx;
					lastClickMs = now;
					if ( dbl ) openSelectedPrescription();
				}
			}
		}

		if ( previewPickStage.info.pMappedData && previewSamplePx.x >= 0 ) {
			uint32_t picked = 0u;
			std::memcpy( &picked, previewPickStage.info.pMappedData, sizeof( uint32_t ) );
			const int cand = ( picked >= 1u && picked <= uint32_t( lens->interfaces.size() ) ) ? int( picked - 1u ) : -1;
			hoveredGlassIface = ( cand >= 0 && !lens->interfaces[ cand ].isAir ) ? cand : -1;
		} else {
			hoveredGlassIface = -1;
		}
		if ( previewBox.z > 0 && previewBox.w > 0 && mp.x >= previewBox.x && mp.x < previewBox.x + previewBox.z && mp.y >= previewBox.y && mp.y < previewBox.y + previewBox.w ) {
			if ( std::abs( wy ) > 0.01f ) {
				const float maxScroll = std::max( 0.0f, computeContentHeight( float( previewBox.z ) ) - float( previewBox.w ) );
				previewScrollY = std::clamp( previewScrollY - wy * 36.0f, 0.0f, maxScroll );
			}
			const float texY = float( mp.y - previewBox.y ) + previewScrollY;
			previewHovered = ( texY >= 0.0f && texY < float( previewH ) );
			previewMouseTexPx = previewHovered ? glm::vec2{ ( float( mp.x - previewBox.x ) / float( previewBox.z ) ) * float( previewW ), texY } : glm::vec2{ -1.0f, -1.0f };
			previewSamplePx = previewHovered ? ivec2{ std::clamp( int( previewMouseTexPx.x ), 0, int( previewW ) - 1 ), std::clamp( int( previewMouseTexPx.y ), 0, int( previewH ) - 1 ) } : ivec2{ -1, -1 };
		} else {
			previewHovered = false;
			previewSamplePx = { -1, -1 };
			hoveredGlassIface = -1;
		}
		if ( hoveredGlassIface != lastRenderedHoverIface || previewHovered ) renderDirty = true;
	}

	void drawListWindow( win98Manager_t& mgr, textLayer_t* lyr ) {
		auto* w = mgr.getWindow( "lensBrowserListWin" );
		if ( !w || !lyr ) return;
		const int startRow = 8, boxX = w->x + 16, boxY = w->y + 8 + startRow * 16, boxW = w->w - 32, boxH = std::max( 64, ( w->y + w->h - 14 ) - boxY );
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
		const int rightW = std::max( 220, ( w->x + w->w - 14 ) - rightX );

		const int hdrY = w->y + 8 + 2 * 16 - 3;
		mgr.pushQuad( float( leftX ), float( hdrY ), float( w->w - 28 ), 22.0f, { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 49u );
		const std::string fnStr = ( selectedIdx >= 0 && selectedIdx < int( files.size() ) ) ? files[ selectedIdx ].filename().string() : "<none>";
		const std::string lblStr = lens->name.empty() ? "<unnamed>" : lens->name;
		lyr->writeString( { 2, 2 }, fmt::format( "File: {}  |  Label: {}", fnStr, lblStr ), { 235, 228, 255 } );

		const int topRow = 4;
		const int bodyY = w->y + 8 + topRow * 16;
		const int bodyH = std::max( 260, ( w->y + w->h - 14 ) - bodyY );
		const int statsH = 220;
		const int tableH = std::max( 80, bodyH - statsH - 8 );
		const int statsY = bodyY + tableH + 8;
		const int statsRow = ( statsY - ( w->y + 8 ) + 15 ) / 16;

		viewTableBox = { leftX, bodyY, leftW, tableH };
		drawLensTableBox( mgr, lyr, *lens, leftX, bodyY, leftW, tableH, topRow, 2, selectedTableRow, w->basePickId + 50u );
		drawLensStatsBox( mgr, lyr, *lens, w->x, leftX, statsY, leftW, statsH, uint32_t( statsRow ), w->basePickId + 70u );

		mgr.pushQuad( float( rightX ), float( bodyY ), float( rightW ), float( bodyH ), { 0.045f, 0.052f, 0.082f, 1.0f }, 2u, w->basePickId + 80u );
		previewBox = { rightX + 3, bodyY + 3, rightW - 6, bodyH - 6 };

		if ( previewTexId != bindless::INVALID_HANDLE ) {
			const float viewX = float( previewBox.x );
			const float viewY = float( previewBox.y );
			const float viewW = float( previewBox.z );
			const float viewH = float( previewBox.w );
			const float contentH = computeContentHeight( viewW );
			const float maxScroll = std::max( 0.0f, contentH - viewH );
			previewScrollY = std::clamp( previewScrollY, 0.0f, maxScroll );

			const float visH = std::min( viewH, contentH );
			const float v0 = previewScrollY / std::max( 1.0f, contentH );
			const float v1 = ( previewScrollY + visH ) / std::max( 1.0f, contentH );
			mgr.quads.push_back( win98Quad_t::makeTextured( { viewX, viewY, viewW, visH }, w->basePickId + 81u, previewTexId, previewPickTexId, v0, v1 ) );

			// Subtle scrollbar indicator when content overflows vertically
			if ( maxScroll > 1.0f ) {
				const float barH = std::max( 20.0f, viewH * ( viewH / contentH ) );
				const float barY = viewY + ( previewScrollY / maxScroll ) * ( viewH - barH );
				mgr.pushQuad( viewX + viewW - 5.0f, barY, 4.0f, barH, { 0.55f, 0.65f, 0.85f, 0.65f }, 0u, w->basePickId + 82u );
			}
		}
	}

	std::vector< glm::vec2 > traceMarginalRay() const {
		std::vector< glm::vec2 > pts;
		if ( lens->interfaces.empty() ) return ( pts );

		const auto codes = lens->computeOccupancyCodes();
		float targetStopY = lens->interfaces[ 0 ].semiAperture * 0.85f;
		int stopIdx = -1;
		for ( size_t i = 0; i < lens->interfaces.size(); ++i ) {
			if ( codes[ i ] == LENS_CODE_APERTURE ) {
				stopIdx = int( i );
				targetStopY = lens->interfaces[ i ].semiAperture;
				break;
			}
		}

		auto traceFromY0 = [ & ]( float startY, std::vector< glm::vec2 >* outPts ) -> float {
			glm::vec2 pos{ -std::max( 4.0f, lens->interfaces[ 0 ].thickness * 0.45f ), startY };
			glm::vec2 dir{ 1.0f, 0.0f };
			float prevN = 1.0003f;
			float zCursor = 0.0f;
			float stopY = startY;
			if ( outPts ) outPts->push_back( pos );

			for ( size_t i = 0; i < lens->interfaces.size(); ++i ) {
				const auto& itf = lens->interfaces[ i ];
				const float nextN = itf.isAir ? 1.0003f : itf.index;
				const bool isPlano = ( std::abs( itf.radius ) >= LENS_INF * 0.5f ) || ( std::abs( itf.radius ) <= 1e-5f );

				glm::vec2 hitPos = pos;
				glm::vec2 normal{ -1.0f, 0.0f };

				if ( isPlano ) {
					const float t = ( zCursor - pos.x ) / std::max( 1e-6f, dir.x );
					hitPos = pos + dir * t;
				} else {
					const float R = itf.radius;
					const float absR = std::abs( R );
					const glm::vec2 ctr{ zCursor + R, 0.0f };
					const glm::vec2 oc = pos - ctr;
					const float b = glm::dot( oc, dir );
					const float cTerm = glm::dot( oc, oc ) - absR * absR;
					const float disc = std::max( 0.0f, b * b - cTerm );
					const float sq = std::sqrt( disc );
					const float t = ( R > 0.0f ) ? ( -b - sq ) : ( -b + sq );
					hitPos = pos + dir * t;
					normal = glm::normalize( hitPos - ctr );
					if ( glm::dot( normal, dir ) > 0.0f ) normal = -normal;
				}

				if ( outPts ) outPts->push_back( hitPos );
				if ( int( i ) == stopIdx ) stopY = hitPos.y;

				const float eta = prevN / nextN;
				const float cosI = -glm::dot( normal, dir );
				const float sinT2 = eta * eta * std::max( 0.0f, 1.0f - cosI * cosI );
				if ( sinT2 < 1.0f ) {
					const float cosT = std::sqrt( 1.0f - sinT2 );
					dir = glm::normalize( eta * dir + ( eta * cosI - cosT ) * normal );
				}

				pos = hitPos;
				prevN = nextN;
				zCursor += itf.thickness;
			}

			const float filmZ = zCursor + lens->focusAdjust;
			const float tFilm = ( filmZ - pos.x ) / std::max( 1e-6f, dir.x );
			if ( outPts ) outPts->push_back( pos + dir * tFilm );
			return ( stopY );
		};

		float initY = std::min( lens->interfaces[ 0 ].semiAperture * 0.90f, targetStopY * 1.4f );
		if ( stopIdx >= 0 ) {
			const float maxY0 = lens->interfaces[ 0 ].semiAperture * 0.98f;
			float yA = std::clamp( targetStopY * 0.8f, 0.5f, maxY0 );
			float yB = std::clamp( targetStopY * 1.45f, 1.0f, maxY0 );
			float fA = traceFromY0( yA, nullptr ) - targetStopY;
			float fB = traceFromY0( yB, nullptr ) - targetStopY;
			for ( int iter = 0; iter < 8; ++iter ) {
				if ( std::abs( fB - fA ) < 1e-6f ) break;
				const float yNext = std::clamp( yB - fB * ( yB - yA ) / ( fB - fA ), 0.25f, maxY0 );
				yA = yB;
				fA = fB;
				yB = yNext;
				fB = traceFromY0( yB, nullptr ) - targetStopY;
			}
			initY = yB;
		}
		traceFromY0( initY, &pts );
		return ( pts );
	}

	void render( VkCommandBuffer cmd, pipelineManager_t& pipelines, VkDevice device, descriptorAllocator_t& alloc, VkImage targetDraw, uint32_t seed, uint32_t frame ) {
		if ( gui ) {
			if ( auto* vw = gui->getWindow( "lensBrowserViewWin" ); vw && vw->visible ) {
				const int rightW = std::max( 220, ( vw->x + vw->w - 14 ) - ( vw->x + 14 + 696 + 10 ) );
				const uint32_t reqW = uint32_t( std::max( 128, rightW - 6 ) );
				const uint32_t reqH = uint32_t( std::ceil( computeContentHeight( float( reqW ) ) ) );
				ensurePreviewSize( reqW, reqH );
			}
		}
		if ( renderDirty && ubo.info.pMappedData ) {
			const gpuLensDescription_t packed = lens->packGpuDescription();
			const auto computedGroups = lens->computeGroups();
			const auto rayVerts = traceMarginalRay();

			const float sysLen = std::max( 10.0f, packed.totalSystemThickness );
			const float spanX = sysLen + 2.0f * std::max( 4.0f, sysLen * 0.06f );
			const float reqTopY = std::max( { 8.0f, packed.maxSemiAperture * 1.12f, packed.filmSize.y * 0.55f } );
			const float mmPerPx = spanX / float( std::max( 1u, previewW ) );
			const float axisPx = std::ceil( reqTopY / mmPerPx );
			const float topMaxY = axisPx * mmPerPx;
			const float centerX = sysLen * 0.5f;

			float maxPower = 0.001f;
			for ( const auto& grp : computedGroups ) {
				if ( grp.valid ) maxPower = std::max( maxPower, std::abs( grp.power ) );
			}

			float minIor = 10.0f;
			float maxIor = 0.0f;
			float minAbbe = 1000.0f;
			float maxAbbe = 0.0f;
			bool hasGlass = false;
			for ( const auto& itf : lens->interfaces ) {
				if ( itf.isAir ) continue;
				hasGlass = true;
				minIor = std::min( minIor, itf.index );
				maxIor = std::max( maxIor, itf.index );
				minAbbe = std::min( minAbbe, itf.abbeNumber );
				maxAbbe = std::max( maxAbbe, itf.abbeNumber );
			}
			if ( !hasGlass ) {
				minIor = 1.45f;
				maxIor = 1.85f;
				minAbbe = 20.0f;
				maxAbbe = 85.0f;
			} else {
				const float padIor = std::max( 0.03f, ( maxIor - minIor ) * 0.15f );
				const float padAbbe = std::max( 4.0f, ( maxAbbe - minAbbe ) * 0.15f );
				minIor = std::max( 1.0f, minIor - padIor );
				maxIor = maxIor + padIor;
				minAbbe = std::max( 1.0f, minAbbe - padAbbe );
				maxAbbe = maxAbbe + padAbbe;
			}

			cachedMaxPower = maxPower;
			cachedMinIor = minIor;
			cachedMaxIor = maxIor;
			cachedMinAbbe = minAbbe;
			cachedMaxAbbe = maxAbbe;

			const uint32_t grpCount = std::min< uint32_t >( uint32_t( computedGroups.size() ), MAX_LENS_GROUPS );
			const uint32_t rayCount = std::min< uint32_t >( uint32_t( rayVerts.size() ), MAX_RAY_VERTS );

			crossSectionUbo_t data{};
			data.fitBounds = glm::vec4( centerX - spanX * 0.5f, centerX + spanX * 0.5f, topMaxY, axisPx );
			data.systemMeta = glm::vec4( packed.totalSystemThickness, packed.maxSemiAperture, std::max( 4.0f, packed.filmSize.y * 0.5f ), packed.numElements );
			data.chartMeta = glm::vec4( float( grpCount ), maxPower, float( previewW ), float( previewH ) );
			data.iorAbbeRange = glm::vec4( minIor, maxIor, minAbbe, maxAbbe );
			data.hoverMeta = glm::vec4( float( hoveredGlassIface ), previewMouseTexPx.x, previewMouseTexPx.y, previewHovered ? 1.0f : 0.0f );
			std::memcpy( data.interfaces, packed.interfaces, sizeof( data.interfaces ) );
			for ( uint32_t g = 0; g < grpCount; ++g ) {
				data.groups[ g ] = { computedGroups[ g ].startZ, computedGroups[ g ].endZ, computedGroups[ g ].power, computedGroups[ g ].groupIndex };
			}
			for ( uint32_t r = 0; r < rayCount; ++r ) {
				data.rayPoints[ r ] = glm::vec4( rayVerts[ r ].x, rayVerts[ r ].y, float( rayCount ), 0.0f );
			}
			std::memcpy( ubo.info.pMappedData, &data, sizeof( data ) );

			if ( auto* pipe = pipelines.get( "LensCrossSection" ) ) pipe->invoke( cmd, device, alloc, seed, frame );
			vk::transitionImage( cmd, previewImg, VK_IMAGE_LAYOUT_GENERAL );
			if ( previewPickImg.image != VK_NULL_HANDLE ) vk::transitionImage( cmd, previewPickImg, VK_IMAGE_LAYOUT_GENERAL );
			lastRenderedHoverIface = hoveredGlassIface;
			renderDirty = false;
		}
		if ( previewSamplePx.x >= 0 && previewSamplePx.y >= 0 && previewPickImg.image != VK_NULL_HANDLE && previewPickStage.buffer != VK_NULL_HANDLE ) {
			vk::transitionImage( cmd, previewPickImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			VkBufferImageCopy reg{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { previewSamplePx.x, previewSamplePx.y, 0 }, { 1, 1, 1 } };
			vkCmdCopyImageToBuffer( cmd, previewPickImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, previewPickStage.buffer, 1, &reg );
			vk::transitionImage( cmd, previewPickImg, VK_IMAGE_LAYOUT_GENERAL );
		}
		VkClearColorValue clr{ { 0.045f, 0.052f, 0.078f, 1.0f } };
		VkImageSubresourceRange rng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, targetDraw, VK_IMAGE_LAYOUT_GENERAL, &clr, 1, &rng );
	}

	void shutdown() {
		if ( previewTexId != bindless::INVALID_HANDLE && bindless ) bindless->unregisterSampledImage( previewTexId );
		if ( previewPickTexId != bindless::INVALID_HANDLE && bindless ) bindless->unregisterSampledImage( previewPickTexId );
		if ( vkCtx && previewImg.image != VK_NULL_HANDLE ) vkCtx->destroyImage( previewImg );
		if ( vkCtx && previewPickImg.image != VK_NULL_HANDLE ) vkCtx->destroyImage( previewPickImg );
		if ( vkCtx && previewPickStage.buffer != VK_NULL_HANDLE ) vkCtx->destroyBuffer( previewPickStage );
		if ( vkCtx && ubo.buffer != VK_NULL_HANDLE ) vkCtx->destroyBuffer( ubo );
	}
};

#endif
