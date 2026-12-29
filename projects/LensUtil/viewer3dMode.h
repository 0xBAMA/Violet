#ifndef VIEWER3DMODE_H
#define VIEWER3DMODE_H

#include "bvhSystem.h"
#include "gltfSceneLoader.h"
#include "inputHandler.h"
#include "lens.h"
#include "prismRenderer.h"
#include "scene3dShared.h"
#include "vk/pipelineManager.h"
#include "vk/textureManager.h"
#include "win98Gui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <random>
#include <vector>

struct alignas( 16 ) view3dUbo_t {
	glm::vec4 camPos{ 0.0f, 0.0f, -150.0f, 0.0f };
	glm::vec4 camFwd{ 0.0f, 0.0f, 1.0f, 0.0f };
	glm::vec4 camRight{ 1.0f, 0.0f, 0.0f, 0.0f };
	glm::vec4 camUp{ 0.0f, 1.0f, 0.0f, 0.0f };
	glm::vec4 lensPivot{ 0.0f, 0.0f, 25.0f, 0.0f };
	glm::vec4 lensRot0{ 1.0f, 0.0f, 0.0f, 0.0f };
	glm::vec4 lensRot1{ 0.0f, 1.0f, 0.0f, 0.0f };
	glm::vec4 lensRot2{ 0.0f, 0.0f, 1.0f, 0.0f };
	glm::uvec4 meta{ 1280u, 720u, 0u, 0u };
	glm::uvec4 modeMeta{ 1u, 0u, 0u, 0u };
	glm::uvec4 wallTexMeta{ 0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu };
	glm::mat4 camToWorld{ 1.0f };
	gpuLensDescription_t lensDesc{};
	glm::vec4 pupilBounds[ 256 ]{};
	glm::vec4 pupilCorr[ 64 ]{};
	glm::vec4 sceneMin{ -460.0f, -190.0f, -435.0f, 0.0f };
	glm::vec4 sceneMax{ 460.0f, 290.0f, 485.0f, 0.0f };
	float lastVizH = -1.0f;
};

struct animKeyframe_t {
	glm::vec3 camPos{ 0.0f };
	glm::quat camOrientation{ 1.0f, 0.0f, 0.0f, 0.0f };
	float sunTheta = 30.0f;
	float sunPhi = 310.0f;
	float focusAdjust = 0.0f;
	float macroScale = 1.0f;
};
struct viewer3dMode_t {
	std::vector< animKeyframe_t > keyframes;
	bool animRendering = false;
	int animFrameIdx = 0;
	int lastLutAnimFrame = -1;
	int animSampleIdx = 0;
	int animTotalFrames = 60;
	int animOutW = 1280;
	int animOutH = 720;
	int animSamplesPerFrame = 16;
	float animShutter = 0.5f;
	std::filesystem::path animOutDir;
	glm::vec4 cachedPupilBounds[ 256 ]{};
	glm::vec4 cachedPupilCorr[ 64 ]{};
	bool pupilLutDirty = true;
	float lastLutFocus = -9999.0f, lastLutAp = -1.0f, lastLutFilmW = -1.0f, lastLutFilmH = -1.0f;
	size_t lastLutIfaceCount = 0;
	bool active = false;
	bool lensSimMode = false;
	float lastMacroScale = 1.0f, lastShowroomScale = 1.0f, lastSimFocus = 0.0f, lastSimAp = 1.0f, lastFilmW = 36.0f, lastFilmH = 24.0f;
	int lastFilmPreset = 0;
	glm::quat camOrientation = glm::angleAxis( 0.65f, glm::vec3( 0.0f, 1.0f, 0.0f ) ) * glm::angleAxis( -0.22f, glm::vec3( 1.0f, 0.0f, 0.0f ) );
	glm::quat lensOrientation = glm::quat( 1.0f, 0.0f, 0.0f, 0.0f );
	float distance = 160.0f;
	glm::vec3 target{ 0.0f, 0.0f, 25.0f };
	glm::vec3 camPos{ -95.0f, 45.0f, -110.0f };
	float lastSunTheta = 30.0f, lastSunPhi = 310.0f, lastSunSpread = 3.5f;
	uint32_t sampleIdx = 0u;
	int lastSkirtMode = -1, lastRenderMode = -1, lastSceneMode = 0, lastPreview3d = 0;
	gltfSceneCache_t gltfLandscape;
	gltfSceneCache_t gltfPowerplant;
	gltfSceneCache_t gltfSanMiguel;
	gltfSceneCache_t gltfNenovGreeble;
	lens_t* lens = nullptr;
	win98Manager_t* gui = nullptr;
	vulkanContext_t* vkCtx = nullptr;
	pipelineManager_t* pipes = nullptr;
	textureManager_t* texMgr = nullptr;
	pbrMaterialSet_t wallMat{};
	allocatedImage_t* drawImg = nullptr;
	allocatedImage_t* depthImg = nullptr;
	uint32_t accumBindlessId = bindless::INVALID_HANDLE;
	allocatedImage_t accumImg{};
	bvhAccel_t bvh;
	uint32_t tileSize = 32u;
	int lastTileSizeOpt = 0;
	std::vector< glm::uvec2 > tileList;
	std::vector< uint32_t > tileSamples;
	uint32_t tileOffset = 0u, tilesW = 0u, tilesH = 0u, tilesPerBatch = 8u;
	float tileBudgetMs = 8.0f;
	VkQueryPool tsPool = VK_NULL_HANDLE;
	bool tsValid = false;
	allocatedBuffer_t tileBuf[ FRAME_OVERLAP ]{};
	uint32_t ringSlot = 0u;
	uint32_t tileCap = 0u;
	allocatedBuffer_t ubo[ FRAME_OVERLAP ]{};
	allocatedBuffer_t lutParamUbo{};
	allocatedBuffer_t lutOutSsbo{};
	allocatedBuffer_t depthPickStage{};
	allocatedBuffer_t animStageBuf{};
	VkDeviceSize animStageCap = 0;
	allocatedBuffer_t rgb2SpecBuf{};
	ivec2 afPendingPx{ -1, -1 };

	void resetTiles( uint32_t w, uint32_t h ) {
		tilesW = std::max( 1u, ( w + tileSize - 1u ) / tileSize );
		tilesH = std::max( 1u, ( h + tileSize - 1u ) / tileSize );
		uint32_t total = tilesW * tilesH;
		tileList.clear();
		tileList.reserve( total );
		for ( uint32_t y = 0; y < tilesH; ++y )
			for ( uint32_t x = 0; x < tilesW; ++x )
				tileList.push_back( { x * tileSize, y * tileSize } );
		static std::mt19937 rng{ std::random_device{}() };
		std::shuffle( tileList.begin(), tileList.end(), rng );
		tileSamples.assign( total, 0u );
		if ( vkCtx && accumImg.image != VK_NULL_HANDLE ) {
			vkCtx->immediateSubmit( [ & ]( VkCommandBuffer c ) {
				VkClearColorValue z{};
				VkImageSubresourceRange r = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
				vkCmdClearColorImage( c, accumImg.image, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &r );
			} );
		}
		tileOffset = 0u;
		sampleIdx = 0u;
		if ( !animRendering ) {
			tilesPerBatch = std::max< uint32_t >( 32u, tilesW * tilesH / 16u );
			tsValid = false;
		}
	}

	void ensureAccumImage( VkExtent2D ext ) {
		if ( ext.width == 0 || ext.height == 0 || !vkCtx ) return;
		if ( accumImg.image != VK_NULL_HANDLE && accumImg.extent.width == ext.width && accumImg.extent.height == ext.height ) return;
		vkDeviceWaitIdle( vkCtx->device );
		if ( accumImg.image != VK_NULL_HANDLE ) vkCtx->destroyImage( accumImg );
		if ( accumBindlessId != bindless::INVALID_HANDLE && texMgr && texMgr->bindless ) {
			texMgr->bindless->unregisterSampledImage( accumBindlessId );
			accumBindlessId = bindless::INVALID_HANDLE;
		}
		accumImg = vkCtx->createImage( { ext.width, ext.height, 1 }, VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "Lens3dAccum" );
		if ( texMgr && texMgr->bindless ) accumBindlessId = texMgr->bindless->registerSampledImage( accumImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		vkCtx->immediateSubmit( [ & ]( VkCommandBuffer c ) { vk::transitionImage( c, accumImg, VK_IMAGE_LAYOUT_GENERAL ); } );
		{
			PROFILE_SCOPE( "viewer3d::resetTiles" );
			resetTiles( ext.width, ext.height );
		}
	}

	void init( vulkanContext_t& ctx, textureManager_t& tm, pipelineManager_t& pm, win98Manager_t& guiMgr, allocatedImage_t* targetImg, allocatedImage_t* targetDepth, lens_t& sharedLens ) {
		depthImg = targetDepth;
		texMgr = &tm;
		vkCtx = &ctx;
		pipes = &pm;
		gui = &guiMgr;
		drawImg = targetImg;
		lens = &sharedLens;
		bvh.init( &ctx, 64 );
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s )
			ubo[ s ] = vkCtx->createBuffer( sizeof( view3dUbo_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Lens3dViewUBO" );
		lutParamUbo = vkCtx->createBuffer( sizeof( glm::vec4 ) * 2 + sizeof( gpuInterfaceDescription_t ) * 32, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Lens3dLutParam" );
		lutOutSsbo = vkCtx->createBuffer( sizeof( glm::vec4 ) * 320, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Lens3dLutOut" );
		depthPickStage = vkCtx->createBuffer( 32, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU, "Lens3dDepthPick" );
		{
			std::ifstream fLut( RGB2SPEC_LUT_PATH, std::ios::binary );
			char hdr[ 4 ]{};
			uint32_t res = 0u;
			if ( fLut.read( hdr, 4 ) && std::memcmp( hdr, "SPEC", 4 ) == 0 && fLut.read( reinterpret_cast< char* >( &res ), 4 ) && res >= 2u ) {
				size_t floats = size_t( res ) + size_t( 3 ) * res * res * res * 3;
				rgb2SpecBuf = vkCtx->createBuffer( 16 + floats * sizeof( float ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Rgb2SpecLUT" );
				auto* dst = reinterpret_cast< uint32_t* >( rgb2SpecBuf.info.pMappedData );
				dst[ 0 ] = res;
				dst[ 1 ] = dst[ 2 ] = dst[ 3 ] = 0u;
				fLut.read( reinterpret_cast< char* >( dst + 4 ), std::streamsize( floats * sizeof( float ) ) );
			} else {
				rgb2SpecBuf = vkCtx->createBuffer( 32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Rgb2SpecDummy" );
				std::memset( rgb2SpecBuf.info.pMappedData, 0, 32 );
			}
		}
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s )
			tileBuf[ s ] = vkCtx->createBuffer( 65536 * sizeof( glm::uvec4 ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Lens3dTiles" );
		VkQueryPoolCreateInfo qpi{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
		qpi.queryType = VK_QUERY_TYPE_TIMESTAMP;
		qpi.queryCount = 2;
		vkCreateQueryPool( vkCtx->device, &qpi, nullptr, &tsPool );
		ensureAccumImage( { drawImg->extent.width, drawImg->extent.height } );
		ensurePipeline();
		win98Window_t w{ "lens3dWin", "Showroom Settings", 28, 36, 330, 365, false, false, false, false };
		w.elements.push_back( { "lblControls3d", "WASD/ZX: Move | QE: Roll | LMB: Look", "", win98ElemType_e::LABEL } );
		w.elements.push_back( { "sldSunTheta", "Sun Theta (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 30.0f, 2.0f, 85.0f } );
		w.elements.push_back( { "sldSunPhi", "Sun Phi (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 310.0f, 0.0f, 360.0f } );
		w.elements.push_back( { "sldSunSpread", "Sun Spread Angle (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 3.5f, 0.1f, 18.0f } );
		w.elements.push_back( { "lblSkirts", "Skirts / Flocking:", "", win98ElemType_e::LABEL } );
		win98Element_t drpSkirt{ "drpSkirts", "Skirts", "", win98ElemType_e::DROPDOWN };
		drpSkirt.options = { "None", "Ghost", "Opaque" };
		drpSkirt.iVal = 1;
		w.elements.push_back( drpSkirt );
		w.elements.push_back( { "lblRender3d", "Render Mode:", "", win98ElemType_e::LABEL } );
		win98Element_t drpMode{ "drpRender3d", "Render Mode", "", win98ElemType_e::DROPDOWN };
		drpMode.options = { "Hashed Surfaces", "Spectral Glass Trace" };
		drpMode.iVal = 0;
		w.elements.push_back( drpMode );
		w.elements.push_back( { "sldBrightness3d", "Brightness", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.10f, 4.0f } );
		w.elements.push_back( { "sldShowroomScale", "Lens Scale", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.25f, 3.0f } );
		w.elements.push_back( { "btnReset3dCam", "Reset Camera & Lens Orientation", "", win98ElemType_e::BUTTON } );
		gui->addWindow( std::move( w ) );
		gui->bindButton( "lens3dWin", "btnReset3dCam", [ this ]() {
			camOrientation = glm::angleAxis( 0.65f, glm::vec3( 0.0f, 1.0f, 0.0f ) ) * glm::angleAxis( -0.22f, glm::vec3( 1.0f, 0.0f, 0.0f ) );
			lensOrientation = glm::quat( 1.0f, 0.0f, 0.0f, 0.0f );
			camPos = target - glm::mat3_cast( camOrientation )[ 2 ] * distance;
			pupilLutDirty = true;
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
		} );

		win98Window_t sw{ "lensSim3dWin", "3D Optical Simulator", 28, 36, 355, 495, false, false, false, false };
		sw.elements.push_back( { "lblSim3dCtrl", "WASD/ZX: Move | QE: Roll | Shift+Click: AF", "", win98ElemType_e::LABEL } );
		win98Element_t drpScn{ "drpScene3d", "3D Scene", "", win98ElemType_e::DROPDOWN };
		drpScn.options = { "Globe Theater", "Landscape GLTF", "Powerplant GLB", "San Miguel GLB", "Nenov Greeble GLB" };
		drpScn.iVal = 0;
		sw.elements.push_back( drpScn );
		win98Element_t drpFilm{ "drpFilm3d", "Film Format", "", win98ElemType_e::DROPDOWN };
		drpFilm.options = { "Full Frame (36x24)", "IMAX 15/70 (70.41x52.63)", "120 Film 6x7 (56x67)", "Phase One IQ4 (54x40)", "Dynavision (52.63x37.72)", "Todd-AO (52.63x23.01)", "Hasselblad H6D-50C (43.8x32.9)", "Super 35 (24.89x18.66)", "APS-C Fuji (23.6x15.6)", "Academy 35 (21.95x16)", "Micro Four Thirds (17.3x13)", "Super 16 (12.5x7.41)", "Super 8 (5.79x4.01)", "iPhone XS (5.76x4.29)", "iPhone 6 (4.8x3.6)", "Custom" };
		drpFilm.iVal = 0;
		sw.elements.push_back( drpFilm );
		sw.elements.push_back( { "sldFilmW3d", "Custom Film Width (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 36.0f, 2.0f, 1200.0f } );
		sw.elements.push_back( { "sldFilmH3d", "Custom Film Height (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 24.0f, 2.0f, 1200.0f } );
		sw.elements.push_back( { "sldMacroScale", "Camera Macro Scale (1/x)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.10f, 25.0f } );
		sw.elements.push_back( { "sldSim3dFocus", "Focus Adjust (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.0f, -100.0f, 100.0f } );
		sw.elements.push_back( { "sldSim3dAp", "Aperture Stop Scale", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.15f, 1.0f } );
		sw.elements.push_back( { "sldSim3dSunTheta", "Sun Theta (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 30.0f, 2.0f, 85.0f } );
		sw.elements.push_back( { "sldSim3dSunPhi", "Sun Phi (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 310.0f, 0.0f, 360.0f } );
		sw.elements.push_back( { "sldSim3dSunSpread", "Sun Spread Angle (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 3.5f, 0.1f, 18.0f } );
		sw.elements.push_back( { "sldSim3dBright", "Brightness", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.10f, 4.0f } );
		sw.elements.push_back( { "chkPreview3d", "Fast Preview (Primary + Shadow)", "", win98ElemType_e::CHECKBOX } );
		sw.elements.push_back( { "chkPupilViz", "Show Exit-Pupil LUT Visualizer", "", win98ElemType_e::CHECKBOX } );
		sw.elements.push_back( { "sldPupilVizH", "Pupil Inspect Radius (% Diag)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 50.0f, 0.0f, 100.0f } );
		sw.elements.push_back( { "btnSim3dHome", "Reset Camera Home", "", win98ElemType_e::BUTTON } );
		gui->addWindow( std::move( sw ) );
		win98Window_t aw{ "lensAnim3dWin", "Animation Recorder", 400, 36, 330, 340, false, false, false, false };
		aw.elements.push_back( { "lblAnimStatus", "Animation Keys: 0", "", win98ElemType_e::LABEL } );
		aw.elements.push_back( { "btnAnimAddKey", "Add Keyframe", "", win98ElemType_e::BUTTON } );
		aw.elements.push_back( { "btnAnimClear", "Clear Keyframes", "", win98ElemType_e::BUTTON } );
		aw.elements.push_back( { "sldAnimWidth", "Anim Output Width (px)", "", win98ElemType_e::SLIDER_INT, 0, 0, 1280.0f, 128.0f, 3840.0f, 1280 } );
		aw.elements.push_back( { "sldAnimHeight", "Anim Output Height (px)", "", win98ElemType_e::SLIDER_INT, 0, 0, 720.0f, 128.0f, 2160.0f, 720 } );
		aw.elements.push_back( { "sldAnimFrames", "Anim Total Frames", "", win98ElemType_e::SLIDER_INT, 0, 0, 60.0f, 2.0f, 600.0f, 60 } );
		aw.elements.push_back( { "sldAnimSpp", "Anim Samples / Frame", "", win98ElemType_e::SLIDER_INT, 0, 0, 16.0f, 1.0f, 256.0f, 16 } );
		aw.elements.push_back( { "sldAnimShutter", "Shutter Fraction (Motion Blur)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.5f, 0.0f, 1.0f } );
		win98Element_t drpTile{ "drpTileSize", "Tile Size (px)", "", win98ElemType_e::DROPDOWN };
		drpTile.options = { "32 x 32", "64 x 64", "128 x 128", "256 x 256" };
		drpTile.iVal = 1;
		aw.elements.push_back( drpTile );
		aw.elements.push_back( { "sldAnimBudgetMs", "Anim GPU Budget / Frame (ms)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 28.0f, 8.0f, 80.0f } );
		aw.elements.push_back( { "btnAnimRender", "Render Animation (PNGs)", "", win98ElemType_e::BUTTON } );
		gui->addWindow( std::move( aw ) );
		win98Window_t pw{ "pupilVizWin", "Exit-Pupil LUT Visualizer", 745, 36, 540, 320, false, true, false, true };
		pw.customDraw = [ this ]( win98Manager_t& mgr, textLayer_t* lyr ) { drawPupilViz( mgr, lyr ); };
		gui->addWindow( std::move( pw ) );
		gui->bindButton( "lensSim3dWin", "btnSim3dHome", [ this ]() {
			camOrientation = glm::angleAxis( 0.65f, glm::vec3( 0.0f, 1.0f, 0.0f ) ) * glm::angleAxis( -0.22f, glm::vec3( 1.0f, 0.0f, 0.0f ) );
			camPos = target - glm::mat3_cast( camOrientation )[ 2 ] * distance;
			pupilLutDirty = true;
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
		} );
		gui->bindButton( "lensAnim3dWin", "btnAnimAddKey", [ this ]() {
			if ( !gui ) return;
			keyframes.push_back( { camPos, camOrientation, gui->getFloat( "lensSim3dWin", "sldSim3dSunTheta" ), gui->getFloat( "lensSim3dWin", "sldSim3dSunPhi" ), gui->getFloat( "lensSim3dWin", "sldSim3dFocus" ), gui->getFloat( "lensSim3dWin", "sldMacroScale" ) } );
			if ( auto* lbl = gui->findElem( "lensAnim3dWin", "lblAnimStatus" ) ) lbl->label = fmt::format( "Animation Keys: {}", keyframes.size() );
			VIOLET_LOG( "Added keyframe #{} (sun={:.1f}/{:.1f}, focus={:.2f}mm)", keyframes.size(), keyframes.back().sunTheta, keyframes.back().sunPhi, keyframes.back().focusAdjust );
		} );
		gui->bindButton( "lensAnim3dWin", "btnAnimClear", [ this ]() {
			keyframes.clear();
			animRendering = false;
			if ( auto* lbl = gui->findElem( "lensAnim3dWin", "lblAnimStatus" ) ) lbl->label = "Animation Keys: 0";
		} );
		gui->bindButton( "lensAnim3dWin", "btnAnimRender", [ this ]() { startAnimationRender(); } );
	}

	void drawPupilViz( win98Manager_t& mgr, textLayer_t* lyr ) {
		auto* w = mgr.getWindow( "pupilVizWin" );
		if ( !w || !lyr || !lens || lens->interfaces.empty() ) return;
		const float hPct = gui ? gui->getFloat( "lensSim3dWin", "sldPupilVizH" ) : 50.0f;
		const float maxH = 0.5f * glm::length( lens->filmSize );
		const float fh = maxH * ( hPct * 0.01f );
		const auto packed = lens->packGpuDescription();
		const float rSA = std::max( 0.5f, packed.rearElementSA );
		const int lx = w->x + 14, ly = w->y + 38, lw = 256, lh = 220;
		const int rx = lx + lw + 18, ry = ly, rw = 220, rh = 220;
		mgr.pushQuad( float( lx ), float( ly ), float( lw ), float( lh ), { 0.04f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 1u );
		mgr.pushQuad( float( rx ), float( ry ), float( rw ), float( rh ), { 0.04f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 2u );
		const auto* uboPtr = reinterpret_cast< const view3dUbo_t* >( ubo[ ringSlot ].info.pMappedData );
		if ( uboPtr ) {
			for ( int b = 0; b < 256; b += 2 ) {
				const glm::vec4 pb = uboPtr->pupilBounds[ b ];
				if ( pb.x > pb.y ) continue;
				float y0 = float( ly ) + ( 0.5f - 0.48f * pb.w ) * float( lh );
				float y1 = float( ly ) + ( 0.5f - 0.48f * pb.z ) * float( lh );
				mgr.pushQuad( float( lx + b ), y0, 2.0f, std::max( 2.0f, y1 - y0 ), { 0.18f, 0.72f, 0.92f, 0.85f }, 0u, w->basePickId + 3u );
			}
			int curBin = std::clamp( int( ( hPct * 0.01f ) * 255.0f ), 0, 255 );
			mgr.pushQuad( float( lx + curBin ), float( ly + 2 ), 2.0f, float( lh - 4 ), { 1.0f, 0.82f, 0.22f, 1.0f }, 0u, w->basePickId + 4u );
		}
		float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
		int validCells = 0;
		constexpr int G = 32;
		float cw = float( rw - 16 ) / float( G ), ch = float( rh - 16 ) / float( G );
		for ( int iy = 0; iy < G; ++iy )
			for ( int ix = 0; ix < G; ++ix ) {
				float sx = -1.0f + 2.0f * ( float( ix ) + 0.5f ) / float( G );
				float sy = -1.0f + 2.0f * ( float( iy ) + 0.5f ) / float( G );
				if ( sx * sx + sy * sy > 1.0f ) continue;
				glm::vec3 rp( 0.0f, fh, packed.totalSystemThickness );
				glm::vec3 rd = glm::normalize( glm::vec3( sx * rSA, sy * rSA, packed.rearElementZ ) - rp );
				bool ok = true;
				for ( int i = int( lens->interfaces.size() ) - 1; i >= 0; --i ) {
					const auto& itf = packed.interfaces[ i ];
					float sa = itf.semiAperture * ( itf.interfaceCode == 0 ? lens->apertureAdjust : 1.0f );
					glm::vec3 hp = rp, nrm( 0.0f, 0.0f, 1.0f );
					if ( std::abs( itf.radius ) < 1e-4f ) {
						float t = ( itf.axisPos - rp.z ) / rd.z;
						if ( t <= 0.0f ) {
							ok = false;
							break;
						}
						hp = rp + rd * t;
					} else {
						float R = itf.radius, aR = std::abs( R );
						glm::vec3 ctr( 0.0f, 0.0f, itf.axisPos + R ), oc = rp - ctr;
						float bb = glm::dot( oc, rd ), disc = bb * bb - ( glm::dot( oc, oc ) - aR * aR );
						if ( disc < 0.0f ) {
							ok = false;
							break;
						}
						float sq = std::sqrt( disc ), t = ( R > 0.0f ) ? ( -bb + sq ) : ( -bb - sq );
						if ( t <= 0.0f ) {
							ok = false;
							break;
						}
						hp = rp + rd * t;
						nrm = glm::normalize( hp - ctr );
						if ( glm::dot( nrm, rd ) > 0.0f ) nrm = -nrm;
					}
					if ( glm::length( glm::vec2( hp.x, hp.y ) ) > sa ) {
						ok = false;
						break;
					}
					if ( itf.interfaceCode != 0 ) {
						float eta = ( itf.backCauchyA + itf.backCauchyB * 3.35f ) / ( itf.frontCauchyA + itf.frontCauchyB * 3.35f );
						float cI = -glm::dot( nrm, rd ), sT2 = eta * eta * std::max( 0.0f, 1.0f - cI * cI );
						if ( sT2 >= 1.0f ) {
							ok = false;
							break;
						}
						rd = glm::normalize( eta * rd + ( eta * cI - std::sqrt( 1.0f - sT2 ) ) * nrm );
					}
					rp = hp;
				}
				if ( ok ) {
					++validCells;
					minX = std::min( minX, sx );
					maxX = std::max( maxX, sx );
					minY = std::min( minY, sy );
					maxY = std::max( maxY, sy );
				}
				glm::vec4 cellCol = ok ? glm::vec4( 0.24f, 0.88f, 0.52f, 0.92f ) : glm::vec4( 0.28f, 0.08f, 0.12f, 0.75f );
				mgr.pushQuad( float( rx + 8 ) + float( ix ) * cw, float( ry + 8 ) + float( G - 1 - iy ) * ch, cw - 0.5f, ch - 0.5f, cellCol, 0u, w->basePickId + 10u );
			}
		float vigPct = 100.0f * float( validCells ) / 804.0f;
		lyr->writeString( { 1, 16 }, fmt::format( "r={:.2f}/{:.1f}mm ({:.0f}%) | Open Pupil: {:.1f}%", fh, maxH, hPct, vigPct ), { 235, 240, 255 } );
	}

	animKeyframe_t evalKeyframeAt( float u ) const {
		if ( keyframes.empty() ) return { camPos, camOrientation, lastSunTheta, lastSunPhi, lastSimFocus, lastMacroScale };
		if ( keyframes.size() == 1 ) return keyframes[ 0 ];
		float pos = std::clamp( u, 0.0f, 1.0f ) * float( keyframes.size() - 1 );
		size_t i0 = std::min< size_t >( size_t( std::floor( pos ) ), keyframes.size() - 2 );
		float f = pos - float( i0 );
		float s = f * f * ( 3.0f - 2.0f * f );
		const auto& a = keyframes[ i0 ];
		const auto& b = keyframes[ i0 + 1 ];
		glm::quat qB = ( glm::dot( a.camOrientation, b.camOrientation ) < 0.0f ) ? -b.camOrientation : b.camOrientation;
		return { glm::mix( a.camPos, b.camPos, s ), glm::normalize( glm::slerp( a.camOrientation, qB, s ) ), glm::mix( a.sunTheta, b.sunTheta, s ), glm::mix( a.sunPhi, b.sunPhi, s ), glm::mix( a.focusAdjust, b.focusAdjust, s ), glm::mix( a.macroScale, b.macroScale, s ) };
	}
	void startAnimationRender() {
		if ( keyframes.size() < 2 || !gui || !drawImg ) {
			VIOLET_WARN( "Add at least 2 keyframes before rendering animation" );
			return;
		}
		animOutW = std::clamp( gui->getInt( "lensAnim3dWin", "sldAnimWidth" ), 64, 7680 );
		animOutH = std::clamp( gui->getInt( "lensAnim3dWin", "sldAnimHeight" ), 64, 4320 );
		animTotalFrames = std::max( 2, gui->getInt( "lensAnim3dWin", "sldAnimFrames" ) );
		animSamplesPerFrame = std::max( 1, gui->getInt( "lensAnim3dWin", "sldAnimSpp" ) );
		animShutter = std::clamp( gui->getFloat( "lensAnim3dWin", "sldAnimShutter" ), 0.0f, 1.0f );
		const std::tm ltm = agnosticLocaltime( std::time( nullptr ) );
		animOutDir = std::filesystem::path( PROJECT_ROOT_DIR ) / "captures" / fmt::format( "anim_{:04d}{:02d}{:02d}_{:02d}{:02d}{:02d}", ltm.tm_year + 1900, ltm.tm_mon + 1, ltm.tm_mday, ltm.tm_hour, ltm.tm_min, ltm.tm_sec );
		std::error_code ec;
		std::filesystem::create_directories( animOutDir, ec );
		animFrameIdx = 0;
		lastLutAnimFrame = -1;
		animSampleIdx = 0;
		animRendering = true;
		ensureAccumImage( { uint32_t( animOutW ), uint32_t( animOutH ) } );
		resetTiles( uint32_t( animOutW ), uint32_t( animOutH ) );
		VIOLET_LOG( "Rendering {} frames ({} spp, shutter={:.2f}) -> {}", animTotalFrames, animSamplesPerFrame, animShutter, animOutDir.generic_string() );
	}
	void saveCurrentFramePng( VkExtent2D ext, int frameNum ) {
		if ( !vkCtx || accumImg.image == VK_NULL_HANDLE || ext.width == 0 || ext.height == 0 ) return;
		VkDeviceSize reqBytes = VkDeviceSize( ext.width ) * ext.height * 16;
		if ( animStageBuf.buffer == VK_NULL_HANDLE || animStageCap < reqBytes ) {
			if ( animStageBuf.buffer != VK_NULL_HANDLE ) vkCtx->destroyBuffer( animStageBuf );
			animStageBuf = vkCtx->createBuffer( reqBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU, "AnimFrameStage" );
			animStageCap = reqBytes;
		}
		vkCtx->immediateSubmit( [ & ]( VkCommandBuffer c ) {
			vk::transitionImage( c, accumImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			VkBufferImageCopy reg{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { ext.width, ext.height, 1 } };
			vkCmdCopyImageToBuffer( c, accumImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, animStageBuf.buffer, 1, &reg );
			vk::transitionImage( c, accumImg, VK_IMAGE_LAYOUT_GENERAL );
		} );
		const auto* src = reinterpret_cast< const float* >( animStageBuf.info.pMappedData );
		std::vector< uint8_t > rgba( size_t( ext.width ) * ext.height * 4, 255u );
		for ( size_t p = 0; p < size_t( ext.width ) * ext.height; ++p ) {
			for ( int ch = 0; ch < 3; ++ch ) {
				float x = std::max( 0.0f, src[ p * 4 + ch ] );
				float m = std::clamp( ( x * ( 2.51f * x + 0.03f ) ) / ( x * ( 2.43f * x + 0.59f ) + 0.14f ), 0.0f, 1.0f );
				float s = ( m <= 0.0031308f ) ? ( m * 12.92f ) : ( 1.055f * std::pow( m, 1.0f / 2.4f ) - 0.055f );
				rgba[ p * 4 + ch ] = uint8_t( std::clamp( s, 0.0f, 1.0f ) * 255.0f + 0.5f );
			}
		}
		stbi_write_png( ( animOutDir / fmt::format( "frame_{:04d}.png", frameNum ) ).string().c_str(), int( ext.width ), int( ext.height ), 4, rgba.data(), int( ext.width * 4 ) );
	}
	void autofocusAtUV( glm::vec2 uv ) {
		if ( !lens || !gui || lens->interfaces.empty() || !drawImg ) return;
		int px = std::clamp( int( uv.x * float( drawImg->extent.width ) ), 0, int( drawImg->extent.width ) - 1 );
		int py = std::clamp( int( uv.y * float( drawImg->extent.height ) ), 0, int( drawImg->extent.height ) - 1 );
		afPendingPx = { px, py };
	}
	void rebuildLensBvh( bool resetCamera = true ) {
		bvh.clear();
		if ( !lens ) return;
		const auto codes = lens->computeOccupancyCodes();
		float rawThick = 0.0f, rawMaxSA = 1.0f;
		for ( size_t i = 0; i < lens->interfaces.size(); ++i ) {
			rawMaxSA = std::max( rawMaxSA, lens->interfaces[ i ].semiAperture );
			if ( !lens->interfaces[ i ].isAir || i + 1 < lens->interfaces.size() ) rawThick += std::max( 0.0f, lens->interfaces[ i ].thickness );
		}
		const float boxExtent = std::max( { 10.0f, rawThick, rawMaxSA * 2.0f } );
		const float lensSc = ( 135.0f / boxExtent ) * lastShowroomScale;
		float zCursor = 25.0f - 0.5f * rawThick * lensSc, maxR = 10.0f;
		glm::vec2 prevCauchy{ 1.0003f, 0.0f };
		for ( size_t i = 0; i < lens->interfaces.size(); ++i ) {
			const auto& itf = lens->interfaces[ i ];
			const glm::vec2 nextCauchy = itf.cauchyCoefficients();
			const float sa = std::max( 0.1f, itf.semiAperture * lensSc );
			const float itfR = ( std::abs( itf.radius ) >= LENS_INF * 0.5f ) ? itf.radius : ( itf.radius * lensSc );
			const float itfT = itf.thickness * lensSc;
			maxR = std::max( maxR, sa );
			if ( lensSimMode ) continue;
			bvhPrimitive_t surf{};
			if ( std::abs( itfR ) >= LENS_INF * 0.5f || std::abs( itfR ) <= 1e-4f )
				surf = bvhPrimitive_t::makeDisk( { 0.0f, 0.0f, zCursor }, { 0.0f, 0.0f, -1.0f }, sa, { 1.0f, 1.0f, 1.0f }, uint32_t( i ) );
			else {
				const float absR = std::abs( itfR ), cSa = std::min( sa, absR * 0.999f );
				surf = bvhPrimitive_t::makeSphericalCap( { 0.0f, 0.0f, zCursor + itfR }, absR, { 0.0f, 0.0f, itfR > 0.0f ? -1.0f : 1.0f }, std::asin( cSa / absR ), { 1.0f, 1.0f, 1.0f }, uint32_t( i ) );
			}
			surf.p2 = glm::vec4( prevCauchy.x, prevCauchy.y, nextCauchy.x, nextCauchy.y );
			bvh.addPrimitive( surf );
			if ( ( codes[ i ] == LENS_CODE_AIR_TO_GLASS || codes[ i ] == LENS_CODE_CEMENTED ) && ( i + 1 < lens->interfaces.size() ) ) {
				const float nextR = ( std::abs( lens->interfaces[ i + 1 ].radius ) >= LENS_INF * 0.5f ) ? lens->interfaces[ i + 1 ].radius : ( lens->interfaces[ i + 1 ].radius * lensSc );
				const float z0 = lens_t::rimPoint( zCursor, itfR, sa ).x, z1 = lens_t::rimPoint( zCursor + itfT, nextR, lens->interfaces[ i + 1 ].semiAperture * lensSc ).x;
				const float r0 = sa, r1 = std::max( 0.1f, lens->interfaces[ i + 1 ].semiAperture * lensSc );
				const glm::vec4 gaP2( nextCauchy.x, nextCauchy.y, 1.0003f, 0.0f );
				auto addEdge = [ & ]( glm::vec3 pA, glm::vec3 pB, float rC, uint32_t idx ) {
					auto gC = bvhPrimitive_t::makeCappedCone( pA, rC, pB, rC, { 1.0f, 1.0f, 1.0f }, 1000u + idx );
					gC.p2 = gaP2;
					bvh.addPrimitive( gC );
					bvh.addPrimitive( bvhPrimitive_t::makeCappedCone( pA, rC + 0.03f, pB, rC + 0.03f, { 0.3f, 0.3f, 0.3f }, 2000u + idx ) );
				};
				if ( std::abs( r0 - r1 ) < 1e-3f )
					addEdge( { 0.0f, 0.0f, z0 }, { 0.0f, 0.0f, z1 }, r0, uint32_t( i ) );
				else if ( r0 > r1 ) {
					addEdge( { 0.0f, 0.0f, z0 }, { 0.0f, 0.0f, z1 }, r0, uint32_t( i ) );
					auto gF = bvhPrimitive_t::makeDisk( { 0.0f, 0.0f, z1 }, { 0.0f, 0.0f, 1.0f }, r0, { 1.0f, 1.0f, 1.0f }, 1500u + uint32_t( i ) );
					gF.p1.w = r1;
					gF.p2 = gaP2;
					bvh.addPrimitive( gF );
					auto sF = bvhPrimitive_t::makeDisk( { 0.0f, 0.0f, z1 + 0.03f }, { 0.0f, 0.0f, 1.0f }, r0 + 0.03f, { 0.3f, 0.3f, 0.3f }, 2500u + uint32_t( i ) );
					sF.p1.w = r1;
					bvh.addPrimitive( sF );
				} else {
					addEdge( { 0.0f, 0.0f, z0 }, { 0.0f, 0.0f, z1 }, r1, uint32_t( i ) );
					auto gF = bvhPrimitive_t::makeDisk( { 0.0f, 0.0f, z0 }, { 0.0f, 0.0f, -1.0f }, r1, { 1.0f, 1.0f, 1.0f }, 1500u + uint32_t( i ) );
					gF.p1.w = r0;
					gF.p2 = gaP2;
					bvh.addPrimitive( gF );
					auto sF = bvhPrimitive_t::makeDisk( { 0.0f, 0.0f, z0 - 0.03f }, { 0.0f, 0.0f, -1.0f }, r1 + 0.03f, { 0.3f, 0.3f, 0.3f }, 2500u + uint32_t( i ) );
					sF.p1.w = r0;
					bvh.addPrimitive( sF );
				}
			}
			zCursor += itfT;
			prevCauchy = nextCauchy;
		}
		target = { 0.0f, 0.0f, 25.0f };
		if ( resetCamera ) {
			distance = 175.0f;
			camPos = target - glm::mat3_cast( camOrientation )[ 2 ] * distance;
		}
		if ( lensSimMode && lastSceneMode == 1 && gltfLandscape.ensureLoaded( std::filesystem::path( PROJECT_ROOT_DIR ).parent_path() / "gltf_research_scenes_landscape/landscape/gltf/landscape_extended.gltf", texMgr ) ) {
			bvh.uploadTwoLevel( gltfLandscape.tlasNodes, gltfLandscape.tlasInsts, gltfLandscape.blasNodes, gltfLandscape.blasPrims );
			bvh.stats.nodeCount = uint32_t( gltfLandscape.tlasNodes.size() );
			bvh.stats.primCount = uint32_t( gltfLandscape.tlasInsts.size() );
			return;
		}
		if ( lensSimMode && lastSceneMode == 2 && gltfPowerplant.ensureLoaded( std::filesystem::path( PROJECT_ROOT_DIR ).parent_path() / "gltf_research_scenes_landscape/powerplant.glb", texMgr ) ) {
			bvh.uploadTwoLevel( gltfPowerplant.tlasNodes, gltfPowerplant.tlasInsts, gltfPowerplant.blasNodes, gltfPowerplant.blasPrims );
			bvh.stats.nodeCount = uint32_t( gltfPowerplant.tlasNodes.size() );
			bvh.stats.primCount = uint32_t( gltfPowerplant.tlasInsts.size() );
			return;
		}
		if ( lensSimMode && lastSceneMode == 3 && gltfSanMiguel.ensureLoaded( std::filesystem::path( PROJECT_ROOT_DIR ).parent_path() / "gltf_research_scenes_landscape/sanmiguel.glb", texMgr ) ) {
			bvh.uploadTwoLevel( gltfSanMiguel.tlasNodes, gltfSanMiguel.tlasInsts, gltfSanMiguel.blasNodes, gltfSanMiguel.blasPrims );
			bvh.stats.nodeCount = uint32_t( gltfSanMiguel.tlasNodes.size() );
			bvh.stats.primCount = uint32_t( gltfSanMiguel.tlasInsts.size() );
			return;
		}
		if ( lensSimMode && lastSceneMode == 4 && gltfNenovGreeble.ensureLoaded( std::filesystem::path( PROJECT_ROOT_DIR ).parent_path() / "gltf_research_scenes_landscape/NenovGreeble.glb", texMgr ) ) {
			bvh.uploadTwoLevel( gltfNenovGreeble.tlasNodes, gltfNenovGreeble.tlasInsts, gltfNenovGreeble.blasNodes, gltfNenovGreeble.blasPrims );
			bvh.stats.nodeCount = uint32_t( gltfNenovGreeble.tlasNodes.size() );
			bvh.stats.primCount = uint32_t( gltfNenovGreeble.tlasInsts.size() );
			return;
		}
		bvh.isTlas = false;
		appendGlobeTheaterScene( bvh, target, 100.0f );
		uint32_t sampleIdx = 0u;
		bvh.rebuildAndUpload();
	}
	void ensurePipeline() {
		if ( !pipes || pipes->get( "Lens3dBvhView" ) ) return;
		computeConfig_t lCfg{ "Lens3dPupilLut", PROJECT_ROOT_DIR "/projects/LensUtil/shaders/pupilLut.comp" };
		lCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( glm::vec4 ) * 2 + sizeof( gpuInterfaceDescription_t ) * 32, 0, [ this ]() { return resource_t( lutParamUbo.buffer ); } }, { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, sizeof( glm::vec4 ) * 320, 0, [ this ]() { return resource_t( lutOutSsbo.buffer ); } } };
		lCfg.dispatch = []( VkCommandBuffer c ) { vkCmdDispatch( c, 256u, 1u, 1u ); };
		pipes->add( lCfg );
		computeConfig_t cfg{ "Lens3dBvhView", PROJECT_ROOT_DIR "/projects/LensUtil/shaders/lens3d.comp" };
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( drawImg ); } }, { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( bvh.activeNodeBuffer() ); } }, { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( bvh.activePrimBuffer() ); } }, { 3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( view3dUbo_t ), 0, [ this ]() { return resource_t( ubo[ ringSlot ].buffer ); } }, { 4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &accumImg ); } }, { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( tileBuf[ ringSlot ].buffer ); } }, { 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( bvh.isTlas ? bvh.tlasNodeBuf.buffer : bvh.activeNodeBuffer() ); } }, { 7, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( bvh.isTlas ? bvh.tlasInstBuf.buffer : bvh.activePrimBuffer() ); } }, { 8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( rgb2SpecBuf.buffer ); } } };
		pipes->add( cfg );
		if ( depthImg ) {
			rasterConfig_t dCfg{};
			dCfg.name = "Lens3dDepthBlit";
			dCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/fullscreen.vert";
			dCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/depthBlit.frag";
			dCfg.drawImage = drawImg;
			dCfg.depthImage = depthImg;
			dCfg.depthTest = true;
			dCfg.depthWrite = true;
			dCfg.depthOp = VK_COMPARE_OP_ALWAYS;
			dCfg.clearDepth = true;
			dCfg.dispatch = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
			pipes->add( dCfg );
		}
	}

	void setActive( bool en, bool sim3d = false ) {
		lensSimMode = sim3d;
		if ( gui ) {
			if ( auto* w1 = gui->getWindow( "lens3dWin" ) ) w1->visible = en && !sim3d;
			if ( auto* w2 = gui->getWindow( "lensSim3dWin" ) ) w2->visible = en && sim3d;
			if ( auto* wa = gui->getWindow( "lensAnim3dWin" ) ) wa->visible = en && sim3d;
			if ( auto* w3 = gui->getWindow( "pupilVizWin" ) ) w3->visible = en && sim3d && ( gui->getInt( "lensSim3dWin", "chkPupilViz" ) != 0 );
		}
		if ( en ) {
			active = true;
			ensurePipeline();
			bool wantTlas = ( sim3d && lastSceneMode >= 1 );
			if ( bvh.stats.primCount == 0 || bvh.isTlas != wantTlas ) rebuildLensBvh();
			pupilLutDirty = true;
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
		} else
			active = false;
	}
	void _unusedSetActive( bool en ) {
		active = en;
		if ( gui )
			if ( auto* w = gui->getWindow( "lens3dWin" ) ) w->visible = en;
		if ( active ) {
			ensurePipeline();
			rebuildLensBvh();
		}
	}

	void update( const inputHandler_t& input, VkExtent2D ext, bool captureKbd, bool captureMouse ) {
		if ( !active ) return;
		bool moved = false;
		const float dt = std::min( 0.05f, std::max( 0.001f, input.millisecondsSinceLastUpdate() * 0.001f ) );
		glm::mat3 cRot = glm::mat3_cast( camOrientation );
		if ( !captureKbd ) {
			float spd = ( input.shiftHeld() ? 450.0f : 160.0f ) * dt;
			float rollSpd = ( input.shiftHeld() ? 1.8f : 0.9f ) * dt;
			glm::vec3 vel( 0.0f );
			if ( input.getState( KEY_W ) ) vel += cRot[ 2 ];
			if ( input.getState( KEY_S ) ) vel -= cRot[ 2 ];
			if ( input.getState( KEY_D ) ) vel -= cRot[ 0 ];
			if ( input.getState( KEY_A ) ) vel += cRot[ 0 ];
			if ( input.getState( KEY_Z ) ) vel += cRot[ 1 ];
			if ( input.getState( KEY_X ) ) vel -= cRot[ 1 ];
			if ( glm::length( vel ) > 1e-4f ) {
				camPos += glm::normalize( vel ) * spd;
				moved = true;
			}
			float rollDir = ( input.getState( KEY_E ) ? 1.0f : 0.0f ) - ( input.getState( KEY_Q ) ? 1.0f : 0.0f );
			if ( std::abs( rollDir ) > 0.0f ) {
				camOrientation = glm::normalize( glm::angleAxis( rollDir * rollSpd, cRot[ 2 ] ) * camOrientation );
				moved = true;
			}
		}
		if ( !captureMouse ) {
			const vec2 d = glm::clamp( input.getMouseDelta(), vec2( -48.0f ), vec2( 48.0f ) );
			if ( lensSimMode && input.shiftHeld() && input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING && ext.width > 0 && ext.height > 0 ) {
				ivec2 mp = input.getMousePos();
				autofocusAtUV( { float( mp.x ) / float( ext.width ), float( mp.y ) / float( ext.height ) } );
				// keep accumImg for AF readback
			} else if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_ON && ( std::abs( d.x ) > 0.0f || std::abs( d.y ) > 0.0f ) ) {
				camOrientation = glm::normalize( glm::angleAxis( d.x * 0.0065f, cRot[ 1 ] ) * glm::angleAxis( -d.y * 0.0065f, cRot[ 0 ] ) * camOrientation );
				moved = true;
			}
			if ( !lensSimMode && input.getState4( MOUSE_BUTTON_RIGHT ) == KEYSTATE_ON && ( std::abs( d.x ) > 0.0f || std::abs( d.y ) > 0.0f ) ) {
				lensOrientation = glm::normalize( glm::angleAxis( d.x * 0.0075f, cRot[ 1 ] ) * glm::angleAxis( -d.y * 0.0075f, cRot[ 0 ] ) * lensOrientation );
				moved = true;
			}
			const float wy = std::clamp( input.getMouseWheel().y, -3.0f, 3.0f );
			if ( std::abs( wy ) > 0.01f ) {
				camPos += cRot[ 2 ] * ( wy * 18.0f );
				moved = true;
			}
		}
		if ( moved ) {
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
		}
	}

	void render( VkCommandBuffer cmd, VkDevice dev, descriptorAllocator_t& alloc, VkExtent2D ext, uint32_t seed, uint32_t frame ) {
		PROFILE_SCOPE( "viewer3d::render" );
		ringSlot = uint32_t( vkCtx ? ( vkCtx->frameNumber % FRAME_OVERLAP ) : 0u );
		if ( !ubo[ ringSlot ].info.pMappedData ) return;
		VkExtent2D targetAccumExt = ( animRendering && lensSimMode ) ? VkExtent2D{ uint32_t( animOutW ), uint32_t( animOutH ) } : ext;
		ensureAccumImage( targetAccumExt );
		VkExtent2D accumExt{ accumImg.extent.width, accumImg.extent.height };
		const char* winId = lensSimMode ? "lensSim3dWin" : "lens3dWin";
		const int preview3d = ( lensSimMode && gui ) ? gui->getInt( "lensSim3dWin", "chkPreview3d" ) : 0;
		const int skirtMode = ( !lensSimMode && gui ) ? gui->getInt( "lens3dWin", "drpSkirts" ) : preview3d;
		const int renderMode = lensSimMode ? 1 : ( gui ? gui->getInt( "lens3dWin", "drpRender3d" ) : 0 );
		const float sunTheta = gui ? gui->getFloat( winId, lensSimMode ? "sldSim3dSunTheta" : "sldSunTheta" ) : 30.0f;
		const float sunPhi = gui ? gui->getFloat( winId, lensSimMode ? "sldSim3dSunPhi" : "sldSunPhi" ) : 310.0f;
		const float sunSpread = gui ? gui->getFloat( winId, lensSimMode ? "sldSim3dSunSpread" : "sldSunSpread" ) : 3.5f;
		const float bright = gui ? gui->getFloat( winId, lensSimMode ? "sldSim3dBright" : "sldBrightness3d" ) : 1.0f;
		const float srScale = ( !lensSimMode && gui ) ? gui->getFloat( "lens3dWin", "sldShowroomScale" ) : 1.0f;
		if ( std::abs( srScale - lastShowroomScale ) > 1e-4f ) {
			lastShowroomScale = srScale;
			rebuildLensBvh( false );
			pupilLutDirty = true;
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
		}
		const float macroSc = ( lensSimMode && gui ) ? gui->getFloat( "lensSim3dWin", "sldMacroScale" ) : 1.0f;
		const float simFocus = ( lensSimMode && gui ) ? gui->getFloat( "lensSim3dWin", "sldSim3dFocus" ) : 0.0f;
		const float simAp = ( lensSimMode && gui ) ? gui->getFloat( "lensSim3dWin", "sldSim3dAp" ) : 1.0f;
		const int filmPreset = ( lensSimMode && gui ) ? gui->getInt( "lensSim3dWin", "drpFilm3d" ) : 0;
		const int scnMode = ( lensSimMode && gui ) ? gui->getInt( "lensSim3dWin", "drpScene3d" ) : 0;
		const int tileOpt = ( lensSimMode && gui ) ? gui->getInt( "lensAnim3dWin", "drpTileSize" ) : 0;
		const uint32_t reqTileSize = 32u << std::clamp( tileOpt, 0, 3 );
		if ( reqTileSize != tileSize ) {
			tileSize = reqTileSize;
			resetTiles( accumExt.width, accumExt.height );
		}
		tileBudgetMs = ( animRendering && lensSimMode && gui ) ? gui->getFloat( "lensAnim3dWin", "sldAnimBudgetMs" ) : 8.0f;
		if ( scnMode != lastSceneMode ) {
			lastSceneMode = scnMode;
			rebuildLensBvh( false );
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
		}
		if ( lensSimMode && gui ) {
			if ( auto* pw = gui->getWindow( "pupilVizWin" ) ) pw->visible = ( gui->getInt( "lensSim3dWin", "chkPupilViz" ) != 0 );
		}
		static constexpr glm::vec2 FILM_PRESETS[ 15 ] = { { 36.0f, 24.0f }, { 70.41f, 52.63f }, { 56.0f, 67.0f }, { 54.0f, 40.0f }, { 52.63f, 37.72f }, { 52.63f, 23.01f }, { 43.8f, 32.9f }, { 24.89f, 18.66f }, { 23.6f, 15.6f }, { 21.95f, 16.0f }, { 17.3f, 13.0f }, { 12.5f, 7.41f }, { 5.79f, 4.01f }, { 5.76f, 4.29f }, { 4.8f, 3.6f } };
		glm::vec2 filmSz = ( filmPreset >= 0 && filmPreset < 15 ) ? FILM_PRESETS[ filmPreset ] : glm::vec2( gui ? gui->getFloat( "lensSim3dWin", "sldFilmW3d" ) : 36.0f, gui ? gui->getFloat( "lensSim3dWin", "sldFilmH3d" ) : 24.0f );
		if ( lensSimMode && gui && filmPreset >= 0 && filmPreset < 15 && filmPreset != lastFilmPreset ) {
			gui->setFloat( "lensSim3dWin", "sldFilmW3d", filmSz.x );
			gui->setFloat( "lensSim3dWin", "sldFilmH3d", filmSz.y );
		}
		if ( lensSimMode && gui && filmPreset >= 0 && filmPreset < 15 && filmPreset != lastFilmPreset ) {
			gui->setFloat( "lensSim3dWin", "sldFilmW3d", filmSz.x );
			gui->setFloat( "lensSim3dWin", "sldFilmH3d", filmSz.y );
		}
		if ( skirtMode != lastSkirtMode || preview3d != lastPreview3d || renderMode != lastRenderMode || std::abs( sunTheta - lastSunTheta ) > 1e-4f || std::abs( sunPhi - lastSunPhi ) > 1e-4f || std::abs( sunSpread - lastSunSpread ) > 1e-4f || std::abs( macroSc - lastMacroScale ) > 1e-4f || std::abs( simFocus - lastSimFocus ) > 1e-4f || std::abs( simAp - lastSimAp ) > 1e-4f || std::abs( filmSz.x - lastFilmW ) > 1e-4f || std::abs( filmSz.y - lastFilmH ) > 1e-4f ) {
			pupilLutDirty = true;
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
			lastSkirtMode = skirtMode;
			lastPreview3d = preview3d;
			lastRenderMode = renderMode;
			lastSunTheta = sunTheta;
			lastSunPhi = sunPhi;
			lastSunSpread = sunSpread;
			lastMacroScale = macroSc;
			lastSimFocus = simFocus;
			lastSimAp = simAp;
			lastFilmW = filmSz.x;
			lastFilmH = filmSz.y;
			lastFilmPreset = filmPreset;
		}
		glm::vec3 effCamPos = camPos;
		glm::quat effCamOri = camOrientation;
		float effSunTheta = sunTheta, effSunPhi = sunPhi, effFocus = simFocus, effMacro = macroSc;
		if ( animRendering && lensSimMode && keyframes.size() >= 2 ) {
			static std::mt19937 animRng{ std::random_device{}() };
			float jitter = ( animSamplesPerFrame > 1 ) ? std::uniform_real_distribution< float >( 0.0f, 1.0f )( animRng ) : 0.0f;
			float tNorm = ( float( animFrameIdx ) + jitter * animShutter ) / float( std::max( 1, animTotalFrames - 1 ) );
			animKeyframe_t kf = evalKeyframeAt( tNorm );
			effCamPos = kf.camPos;
			effCamOri = kf.camOrientation;
			effSunTheta = kf.sunTheta;
			effSunPhi = kf.sunPhi;
			effFocus = kf.focusAdjust;
			effMacro = kf.macroScale;
			if ( auto* lbl = gui->findElem( "lensAnim3dWin", "lblAnimStatus" ) ) lbl->label = fmt::format( "Rendering {}/{} (spp {}/{})", animFrameIdx + 1, animTotalFrames, animSampleIdx + 1, animSamplesPerFrame );
		}
		const glm::mat3 cRot = glm::mat3_cast( effCamOri );
		const glm::mat3 lRot = glm::mat3_cast( lensOrientation );
		glm::mat4 c2w( 1.0f );
		const float invMacro = 1.0f / std::max( 0.01f, effMacro );
		c2w[ 0 ] = glm::vec4( cRot[ 0 ] * invMacro, 0.0f );
		c2w[ 1 ] = glm::vec4( cRot[ 1 ] * invMacro, 0.0f );
		c2w[ 2 ] = glm::vec4( cRot[ 2 ] * invMacro, 0.0f );
		c2w[ 3 ] = glm::vec4( effCamPos, 1.0f );
		uint32_t thetaBits = 0u, phiBits = 0u, spreadBits = 0u;
		if ( lensSimMode ) {
			bool wantTlas = ( lastSceneMode >= 1 );
			if ( bvh.isTlas != wantTlas ) rebuildLensBvh( false );
		}
		std::memcpy( &thetaBits, &effSunTheta, sizeof( uint32_t ) );
		std::memcpy( &phiBits, &effSunPhi, sizeof( uint32_t ) );
		std::memcpy( &spreadBits, &sunSpread, sizeof( uint32_t ) );
		gpuLensDescription_t packedLens{};
		if ( lensSimMode && lens ) {
			lens->filmSize = filmSz;
			lens->focusAdjust = effFocus;
			lens->apertureAdjust = simAp;
			packedLens = lens->packGpuDescription();
		}
		view3dUbo_t data{ glm::vec4( effCamPos, 1.0f ), glm::vec4( cRot[ 2 ], 0.0f ), glm::vec4( -cRot[ 0 ], 0.0f ), glm::vec4( cRot[ 1 ], 0.0f ), glm::vec4( target, bright ), glm::vec4( lRot[ 0 ], 0.0f ), glm::vec4( lRot[ 1 ], 0.0f ), glm::vec4( lRot[ 2 ], 0.0f ), { accumExt.width, accumExt.height, bvh.stats.nodeCount, bvh.isTlas ? 0xFFFFFFFFu : bvh.stats.primCount }, { uint32_t( skirtMode ), uint32_t( renderMode ), sampleIdx, frame }, { thetaBits, spreadBits, lensSimMode ? 1u : 0u, phiBits }, c2w, packedLens };
		bool lensParamsChanged = ( std::abs( effFocus - lastLutFocus ) > 1e-4f || std::abs( simAp - lastLutAp ) > 1e-4f || std::abs( filmSz.x - lastLutFilmW ) > 1e-4f || std::abs( filmSz.y - lastLutFilmH ) > 1e-4f || lens->interfaces.size() != lastLutIfaceCount );
		if ( lensParamsChanged && ( !animRendering || animFrameIdx != lastLutAnimFrame ) ) pupilLutDirty = true;
		bool allowLutNow = !animRendering || ( animFrameIdx != lastLutAnimFrame );
		if ( lensSimMode && lens && !lens->interfaces.empty() && pupilLutDirty && allowLutNow && lutParamUbo.info.pMappedData && lutOutSsbo.info.pMappedData ) {
			pupilLutDirty = false;
			lastLutFocus = effFocus;
			lastLutAp = simAp;
			lastLutFilmW = filmSz.x;
			lastLutFilmH = filmSz.y;
			lastLutIfaceCount = lens->interfaces.size();
			if ( animRendering ) {
				lastLutAnimFrame = animFrameIdx;
				pupilLutDirty = false;
			}
			struct lutParam_t {
				glm::vec4 meta, lensInfo;
				gpuInterfaceDescription_t interfaces[ 32 ];
			} lp{};
			lp.meta = { 0.5f * glm::length( filmSz ), std::max( 0.5f, packedLens.rearElementSA ), packedLens.rearElementZ, packedLens.totalSystemThickness };
			lp.lensInfo = { packedLens.numElements, simAp, 0.0f, 0.0f };
			std::memcpy( lp.interfaces, packedLens.interfaces, sizeof( lp.interfaces ) );
			std::memcpy( lutParamUbo.info.pMappedData, &lp, sizeof( lp ) );
			PROFILE_SCOPE( "viewer3d::pupilLutDispatch" );
			if ( auto* lPipe = pipes->get( "Lens3dPupilLut" ) ) {
				lPipe->invoke( cmd, dev, alloc, seed, frame );
				VkBufferMemoryBarrier2 bar{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
				bar.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
				bar.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
				bar.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
				bar.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT | VK_ACCESS_2_UNIFORM_READ_BIT;
				bar.buffer = lutOutSsbo.buffer;
				bar.size = VK_WHOLE_SIZE;
				VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
				dep.bufferMemoryBarrierCount = 1;
				dep.pBufferMemoryBarriers = &bar;
				vkCmdPipelineBarrier2( cmd, &dep );
			}
			std::memcpy( data.pupilBounds, lutOutSsbo.info.pMappedData, sizeof( data.pupilBounds ) );
			for ( int pass = 0; pass < 12; ++pass ) {
				glm::vec4 tmp[ 256 ];
				std::memcpy( tmp, data.pupilBounds, sizeof( tmp ) );
				for ( int b = 1; b < 255; ++b )
					if ( tmp[ b - 1 ].x <= tmp[ b - 1 ].y && tmp[ b ].x <= tmp[ b ].y && tmp[ b + 1 ].x <= tmp[ b + 1 ].y ) data.pupilBounds[ b ] = 0.25f * tmp[ b - 1 ] + 0.5f * tmp[ b ] + 0.25f * tmp[ b + 1 ];
			}
			float cArea = ( data.pupilBounds[ 0 ].x <= data.pupilBounds[ 0 ].y ) ? std::max( 1e-6f, ( data.pupilBounds[ 0 ].y - data.pupilBounds[ 0 ].x ) * ( data.pupilBounds[ 0 ].w - data.pupilBounds[ 0 ].z ) * 0.25f ) : 1.0f;
			for ( int b = 0; b < 256; ++b )
				data.pupilCorr[ b >> 2 ][ b & 3 ] = 1.0f / cArea;
			std::memcpy( cachedPupilBounds, data.pupilBounds, sizeof( cachedPupilBounds ) );
			std::memcpy( cachedPupilCorr, data.pupilCorr, sizeof( cachedPupilCorr ) );
		} else if ( lensSimMode ) {
			std::memcpy( data.pupilBounds, cachedPupilBounds, sizeof( cachedPupilBounds ) );
			std::memcpy( data.pupilCorr, cachedPupilCorr, sizeof( cachedPupilCorr ) );
		}
		glm::vec3 sMin = ( lensSimMode && lastSceneMode == 1 && gltfLandscape.loaded ) ? gltfLandscape.worldMin : ( ( lensSimMode && lastSceneMode == 2 && gltfPowerplant.loaded ) ? gltfPowerplant.worldMin : ( ( lensSimMode && lastSceneMode == 3 && gltfSanMiguel.loaded ) ? gltfSanMiguel.worldMin : ( ( lensSimMode && lastSceneMode == 4 && gltfNenovGreeble.loaded ) ? gltfNenovGreeble.worldMin : glm::vec3( -460.0f, -190.0f, -435.0f ) ) ) );
		glm::vec3 sMax = ( lensSimMode && lastSceneMode == 1 && gltfLandscape.loaded ) ? gltfLandscape.worldMax : ( ( lensSimMode && lastSceneMode == 2 && gltfPowerplant.loaded ) ? gltfPowerplant.worldMax : ( ( lensSimMode && lastSceneMode == 3 && gltfSanMiguel.loaded ) ? gltfSanMiguel.worldMax : ( ( lensSimMode && lastSceneMode == 4 && gltfNenovGreeble.loaded ) ? gltfNenovGreeble.worldMax : glm::vec3( 460.0f, 290.0f, 485.0f ) ) ) );
		data.sceneMin = glm::vec4( sMin, 0.0f );
		data.sceneMax = glm::vec4( sMax, 0.0f );
		std::memcpy( ubo[ ringSlot ].info.pMappedData, &data, sizeof( data ) );
		if ( tsValid && tsPool != VK_NULL_HANDLE ) {
			uint64_t ts[ 2 ] = { 0, 0 };
			if ( vkGetQueryPoolResults( dev, tsPool, 0, 2, sizeof( ts ), ts, sizeof( uint64_t ), VK_QUERY_RESULT_64_BIT ) == VK_SUCCESS && ts[ 1 ] > ts[ 0 ] ) {
				float lastMs = float( double( ts[ 1 ] - ts[ 0 ] ) * double( vkCtx->timestampPeriod ) * 1e-6 );
				if ( lastMs > 0.05f ) {
					float scale = std::clamp( tileBudgetMs / lastMs, 0.5f, 1.8f );
					uint32_t maxTiles = std::max( 1u, uint32_t( tileList.size() ) );
					tilesPerBatch = std::clamp( uint32_t( std::round( float( tilesPerBatch ) * scale ) ), 1u, maxTiles );
				}
			}
		}
		uint32_t batchCount = ( renderMode == 1 && !tileList.empty() ) ? std::min< uint32_t >( tilesPerBatch, uint32_t( tileList.size() ) ) : 0u;
		if ( batchCount > 0u && tileBuf[ ringSlot ].info.pMappedData ) {
			auto* dst = reinterpret_cast< glm::uvec4* >( tileBuf[ ringSlot ].info.pMappedData );
			for ( uint32_t b = 0; b < batchCount; ++b ) {
				uint32_t idx = ( tileOffset + b ) % uint32_t( tileList.size() );
				uint32_t tFlat = ( tileList[ idx ].y / tileSize ) * tilesW + ( tileList[ idx ].x / tileSize );
				dst[ b ] = { tileList[ idx ].x, tileList[ idx ].y, tileSamples[ tFlat ]++, 0u };
			}
			tileOffset = ( tileOffset + batchCount ) % uint32_t( tileList.size() );
		}
		PROFILE_SCOPE( "viewer3d::bvhDispatch" );
		if ( auto* p = pipes->get( "Lens3dBvhView" ); p && p->descriptors.size() >= 3 ) {
			p->descriptors[ 1 ].size = bvh.nodeBytes();
			p->descriptors[ 2 ].size = bvh.primBytes();
			p->descriptors[ 6 ].size = bvh.isTlas ? bvh.tlasNodeBuf.info.size : bvh.nodeBytes();
			p->descriptors[ 7 ].size = bvh.isTlas ? bvh.tlasInstBuf.info.size : bvh.primBytes();
			if ( tsPool != VK_NULL_HANDLE ) {
				vkCmdResetQueryPool( cmd, tsPool, 0, 2 );
				vkCmdWriteTimestamp2( cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, tsPool, 0 );
			}
			if ( batchCount > 0u ) {
				uint32_t wgPerSide = std::max( 1u, tileSize / 16u );
				p->computeCfg.dispatch = [ wgPerSide, batchCount ]( VkCommandBuffer c ) { vkCmdDispatch( c, wgPerSide, wgPerSide, batchCount ); };
			} else
				p->computeCfg.dispatch = [ ext ]( VkCommandBuffer c ) { vkCmdDispatch( c, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1u ); };
			p->invoke( cmd, dev, alloc, seed, frame );
			if ( tsPool != VK_NULL_HANDLE ) {
				vkCmdWriteTimestamp2( cmd, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, tsPool, 1 );
				tsValid = true;
			}
		}
		vk::transitionImage( cmd, *drawImg, VK_IMAGE_LAYOUT_GENERAL );
		vk::syncImage( cmd, accumImg, VK_IMAGE_LAYOUT_GENERAL );
		if ( depthImg && accumBindlessId != bindless::INVALID_HANDLE && renderMode == 1 ) {
			if ( auto* dp = pipes->get( "Lens3dDepthBlit" ) ) {
				dp->rasterCfg.drawImage = drawImg;
				dp->rasterCfg.depthImage = depthImg;
				dp->pushConstants.param0 = accumBindlessId;
				dp->pushConstants.param1 = ( ext.width & 0xFFFFu ) | ( ( ext.height & 0xFFFFu ) << 16u );
				dp->invoke( cmd, dev, alloc, seed, frame );
				vk::transitionImage( cmd, *drawImg, VK_IMAGE_LAYOUT_GENERAL );
				vk::transitionImage( cmd, *depthImg, VK_IMAGE_LAYOUT_GENERAL, true );
			}
		}
		if ( afPendingPx.x >= 0 && accumImg.image != VK_NULL_HANDLE && depthPickStage.buffer != VK_NULL_HANDLE ) {
			vk::transitionImage( cmd, accumImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			VkBufferImageCopy reg{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { afPendingPx.x, afPendingPx.y, 0 }, { 1, 1, 1 } };
			vkCmdCopyImageToBuffer( cmd, accumImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, depthPickStage.buffer, 1, &reg );
			vk::transitionImage( cmd, accumImg, VK_IMAGE_LAYOUT_GENERAL );
			vkQueueWaitIdle( vkCtx->graphicsQueue );
			float rgba[ 4 ] = { 0.0f, 0.0f, 0.0f, 0.0f };
			if ( depthPickStage.info.pMappedData ) std::memcpy( rgba, depthPickStage.info.pMappedData, sizeof( rgba ) );
			if ( rgba[ 3 ] <= 0.001f ) {
				VIOLET_WARN( "3D Sim AF: no surface depth at pixel ({}, {})", afPendingPx.x, afPendingPx.y );
			} else if ( lens && gui ) {
				float hitDistWorld = ( 1.0f - rgba[ 3 ] ) * 1200.0f;
				float macroSc = std::max( 0.01f, gui->getFloat( "lensSim3dWin", "sldMacroScale" ) );
				float objDistMm = std::clamp( hitDistWorld * macroSc, 15.0f, 25000.0f );
				float shift = lens->estimateFocusAdjust( objDistMm, 0.5461f );
				gui->setFloat( "lensSim3dWin", "sldSim3dFocus", shift );
				VIOLET_LOG( "3D Sim GPU Depth AF: worldDist={:.1f} -> objDist={:.1f}mm -> focusAdjust={:.4f}mm", hitDistWorld, objDistMm, shift );
			}
			afPendingPx = { -1, -1 };
		}
		if ( renderMode == 1 ) ++sampleIdx;
		if ( animRendering && lensSimMode && !tileSamples.empty() ) {
			uint32_t minSpp = *std::min_element( tileSamples.begin(), tileSamples.end() );
			if ( auto* lbl = gui->findElem( "lensAnim3dWin", "lblAnimStatus" ) ) lbl->label = fmt::format( "Rendering {}/{} (spp {}/{})", animFrameIdx + 1, animTotalFrames, minSpp, animSamplesPerFrame );
			if ( int( minSpp ) >= animSamplesPerFrame ) {
				vkQueueWaitIdle( vkCtx->graphicsQueue );
				{
					PROFILE_SCOPE( "viewer3d::saveAnimPng" );
					saveCurrentFramePng( accumExt, animFrameIdx );
				}
				if ( ++animFrameIdx >= animTotalFrames ) {
					animRendering = false;
					ensureAccumImage( ext );
					if ( auto* lbl = gui->findElem( "lensAnim3dWin", "lblAnimStatus" ) ) lbl->label = fmt::format( "Animation Keys: {} (Done!)", keyframes.size() );
					VIOLET_LOG( "Animation complete -> {}", animOutDir.generic_string() );
				} else {
					{
						PROFILE_SCOPE( "viewer3d::resetTiles" );
						resetTiles( accumExt.width, accumExt.height );
					}
				}
			}
		}
	}

	void shutdown() {
		bvh.shutdown();
		if ( vkCtx && accumImg.image != VK_NULL_HANDLE ) {
			vkCtx->destroyImage( accumImg );
			accumImg = {};
		}
		if ( tsPool != VK_NULL_HANDLE && vkCtx ) {
			vkDestroyQueryPool( vkCtx->device, tsPool, nullptr );
			tsPool = VK_NULL_HANDLE;
		}
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s )
			if ( vkCtx && tileBuf[ s ].buffer != VK_NULL_HANDLE ) {
				vkCtx->destroyBuffer( tileBuf[ s ] );
				tileBuf[ s ] = {};
			}
		if ( vkCtx && lutParamUbo.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( lutParamUbo );
			lutParamUbo = {};
		}
		if ( vkCtx && rgb2SpecBuf.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( rgb2SpecBuf );
			rgb2SpecBuf = {};
		}
		if ( vkCtx && animStageBuf.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( animStageBuf );
			animStageBuf = {};
			animStageCap = 0;
		}
		if ( vkCtx && depthPickStage.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( depthPickStage );
			depthPickStage = {};
		}
		if ( vkCtx && lutOutSsbo.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( lutOutSsbo );
			lutOutSsbo = {};
		}
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s )
			if ( vkCtx && ubo[ s ].buffer != VK_NULL_HANDLE ) {
				vkCtx->destroyBuffer( ubo[ s ] );
				ubo[ s ] = {};
			}
	}
};

#endif
