#ifndef VIEWER3DMODE_H
#define VIEWER3DMODE_H

#include "bvhSystem.h"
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
	float lastVizH = -1.0f;
};

struct viewer3dMode_t {
	glm::vec4 cachedPupilBounds[ 256 ]{};
	bool pupilLutDirty = true;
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
	int lastSkirtMode = -1, lastRenderMode = -1;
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
	static constexpr uint32_t TILE_SIZE = 32u;
	std::vector< glm::uvec2 > tileList;
	std::vector< uint32_t > tileSamples;
	uint32_t tileOffset = 0u, tilesW = 0u, tilesH = 0u, tilesPerBatch = 8u;
	float tileBudgetMs = 8.0f;
	VkQueryPool tsPool = VK_NULL_HANDLE;
	bool tsValid = false;
	allocatedBuffer_t tileBuf{};
	uint32_t tileCap = 0u;
	allocatedBuffer_t ubo{};

	void resetTiles( uint32_t w, uint32_t h ) {
		tilesW = std::max( 1u, ( w + TILE_SIZE - 1u ) / TILE_SIZE );
		tilesH = std::max( 1u, ( h + TILE_SIZE - 1u ) / TILE_SIZE );
		uint32_t total = tilesW * tilesH;
		tileList.clear();
		tileList.reserve( total );
		for ( uint32_t y = 0; y < tilesH; ++y )
			for ( uint32_t x = 0; x < tilesW; ++x )
				tileList.push_back( { x * TILE_SIZE, y * TILE_SIZE } );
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
		tilesPerBatch = std::max< uint32_t >( 128u, tilesW * tilesH / 4u );
		tsValid = false;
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
		resetTiles( ext.width, ext.height );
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
		ubo = vkCtx->createBuffer( sizeof( view3dUbo_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Lens3dViewUBO" );
		tileBuf = vkCtx->createBuffer( 65536 * sizeof( glm::uvec4 ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Lens3dTiles" );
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
		win98Element_t drpFilm{ "drpFilm3d", "Film Format", "", win98ElemType_e::DROPDOWN };
		drpFilm.options = { "Full Frame (36x24)", "IMAX 15/70 (70.41x52.63)", "120 Film 6x7 (56x67)", "Phase One IQ4 (54x40)", "Dynavision (52.63x37.72)", "Todd-AO (52.63x23.01)", "Hasselblad H6D-50C (43.8x32.9)", "Super 35 (24.89x18.66)", "APS-C Fuji (23.6x15.6)", "Academy 35 (21.95x16)", "Micro Four Thirds (17.3x13)", "Super 16 (12.5x7.41)", "Super 8 (5.79x4.01)", "iPhone XS (5.76x4.29)", "iPhone 6 (4.8x3.6)", "Custom" };
		drpFilm.iVal = 0;
		sw.elements.push_back( drpFilm );
		sw.elements.push_back( { "sldFilmW3d", "Custom Film Width (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 36.0f, 2.0f, 120.0f } );
		sw.elements.push_back( { "sldFilmH3d", "Custom Film Height (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 24.0f, 2.0f, 120.0f } );
		sw.elements.push_back( { "sldMacroScale", "Camera Macro Scale", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.02f, 8.0f } );
		sw.elements.push_back( { "sldSim3dFocus", "Focus Adjust (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.0f, -35.0f, 35.0f } );
		sw.elements.push_back( { "sldSim3dAp", "Aperture Stop Scale", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.15f, 1.0f } );
		sw.elements.push_back( { "sldSim3dSunTheta", "Sun Theta (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 30.0f, 2.0f, 85.0f } );
		sw.elements.push_back( { "sldSim3dSunPhi", "Sun Phi (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 310.0f, 0.0f, 360.0f } );
		sw.elements.push_back( { "sldSim3dSunSpread", "Sun Spread Angle (deg)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 3.5f, 0.1f, 18.0f } );
		sw.elements.push_back( { "sldSim3dBright", "Brightness", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.10f, 4.0f } );
		sw.elements.push_back( { "chkPupilViz", "Show Exit-Pupil LUT Visualizer", "", win98ElemType_e::CHECKBOX } );
		sw.elements.push_back( { "sldPupilVizH", "Pupil Inspect Radius (% Diag)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 50.0f, 0.0f, 100.0f } );
		sw.elements.push_back( { "btnSim3dHome", "Reset Camera Home", "", win98ElemType_e::BUTTON } );
		gui->addWindow( std::move( sw ) );
		win98Window_t pw{ "pupilVizWin", "Exit-Pupil LUT Visualizer", 400, 36, 540, 320, false, true, false, true };
		pw.customDraw = [ this ]( win98Manager_t& mgr, textLayer_t* lyr ) { drawPupilViz( mgr, lyr ); };
		gui->addWindow( std::move( pw ) );
		gui->bindButton( "lensSim3dWin", "btnSim3dHome", [ this ]() {
			camOrientation = glm::angleAxis( 0.65f, glm::vec3( 0.0f, 1.0f, 0.0f ) ) * glm::angleAxis( -0.22f, glm::vec3( 1.0f, 0.0f, 0.0f ) );
			camPos = target - glm::mat3_cast( camOrientation )[ 2 ] * distance;
			pupilLutDirty = true;
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
		} );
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
		const auto* uboPtr = reinterpret_cast< const view3dUbo_t* >( ubo.info.pMappedData );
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

	void autofocusAtUV( glm::vec2 uv ) {
		if ( !lens || !gui || lens->interfaces.empty() ) return;
		const float macroSc = std::max( 0.01f, gui->getFloat( "lensSim3dWin", "sldMacroScale" ) );
		glm::mat3 cRot = glm::mat3_cast( camOrientation );
		glm::vec2 ndc{ uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f };
		float ar = drawImg ? float( drawImg->extent.width ) / std::max( 1.0f, float( drawImg->extent.height ) ) : 1.777f;
		glm::vec3 rd = glm::normalize( cRot[ 2 ] + cRot[ 0 ] * ( ndc.x * ar * 0.45f ) + cRot[ 1 ] * ( ndc.y * 0.45f ) );
		float hitDistWorld = traceSceneHitDistanceCpu( bvh, camPos, rd );
		float objDistMm = std::clamp( hitDistWorld / macroSc, 15.0f, 25000.0f );
		float wlNm = 546.1f;
		float shift = lens->estimateFocusAdjust( objDistMm, wlNm * 0.001f );
		gui->setFloat( "lensSim3dWin", "sldSim3dFocus", shift );
		VIOLET_LOG( "3D Sim AF: worldDist={:.1f} -> objDist={:.1f}mm -> focusAdjust={:.4f}mm", hitDistWorld, objDistMm, shift );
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
		appendGlobeTheaterScene( bvh, target, 100.0f );
		uint32_t sampleIdx = 0u;
		bvh.rebuildAndUpload();
	}
	void ensurePipeline() {
		if ( !pipes || pipes->get( "Lens3dBvhView" ) ) return;
		computeConfig_t cfg{ "Lens3dBvhView", PROJECT_ROOT_DIR "/projects/LensUtil/shaders/lens3d.comp" };
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( drawImg ); } }, { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( bvh.activeNodeBuffer() ); } }, { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( bvh.activePrimBuffer() ); } }, { 3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( view3dUbo_t ), 0, [ this ]() { return resource_t( ubo.buffer ); } }, { 4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &accumImg ); } }, { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 16384 * sizeof( glm::uvec4 ), 0, [ this ]() { return resource_t( tileBuf.buffer ); } } };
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
			if ( auto* w3 = gui->getWindow( "pupilVizWin" ) ) w3->visible = en && sim3d && ( gui->getInt( "lensSim3dWin", "chkPupilViz" ) != 0 );
		}
		if ( en ) {
			active = true;
			ensurePipeline();
			rebuildLensBvh();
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
		glm::mat3 cRot = glm::mat3_cast( camOrientation );
		if ( !captureKbd ) {
			float spd = input.shiftHeld() ? 7.5f : 2.6f;
			float rollSpd = input.shiftHeld() ? 0.032f : 0.015f;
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
			const vec2 d = input.getMouseDelta();
			if ( lensSimMode && input.shiftHeld() && input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING && ext.width > 0 && ext.height > 0 ) {
				ivec2 mp = input.getMousePos();
				autofocusAtUV( { float( mp.x ) / float( ext.width ), float( mp.y ) / float( ext.height ) } );
				moved = true;
			} else if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_ON && ( std::abs( d.x ) > 0.0f || std::abs( d.y ) > 0.0f ) ) {
				camOrientation = glm::normalize( glm::angleAxis( d.x * 0.0065f, cRot[ 1 ] ) * glm::angleAxis( -d.y * 0.0065f, cRot[ 0 ] ) * camOrientation );
				moved = true;
			}
			if ( !lensSimMode && input.getState4( MOUSE_BUTTON_RIGHT ) == KEYSTATE_ON && ( std::abs( d.x ) > 0.0f || std::abs( d.y ) > 0.0f ) ) {
				lensOrientation = glm::normalize( glm::angleAxis( d.x * 0.0075f, cRot[ 1 ] ) * glm::angleAxis( -d.y * 0.0075f, cRot[ 0 ] ) * lensOrientation );
				moved = true;
			}
			const float wy = input.getMouseWheel().y;
			if ( std::abs( wy ) > 0.01f ) {
				camPos += cRot[ 2 ] * ( wy * 18.0f );
				moved = true;
			}
		}
		if ( moved ) {
			pupilLutDirty = true;
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
		}
	}

	void render( VkCommandBuffer cmd, VkDevice dev, descriptorAllocator_t& alloc, VkExtent2D ext, uint32_t seed, uint32_t frame ) {
		if ( !ubo.info.pMappedData ) return;
		ensureAccumImage( ext );
		const char* winId = lensSimMode ? "lensSim3dWin" : "lens3dWin";
		const int skirtMode = ( !lensSimMode && gui ) ? gui->getInt( "lens3dWin", "drpSkirts" ) : 0;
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
		if ( skirtMode != lastSkirtMode || renderMode != lastRenderMode || std::abs( sunTheta - lastSunTheta ) > 1e-4f || std::abs( sunPhi - lastSunPhi ) > 1e-4f || std::abs( sunSpread - lastSunSpread ) > 1e-4f || std::abs( macroSc - lastMacroScale ) > 1e-4f || std::abs( simFocus - lastSimFocus ) > 1e-4f || std::abs( simAp - lastSimAp ) > 1e-4f || std::abs( filmSz.x - lastFilmW ) > 1e-4f || std::abs( filmSz.y - lastFilmH ) > 1e-4f ) {
			pupilLutDirty = true;
			resetTiles( drawImg ? drawImg->extent.width : 1280u, drawImg ? drawImg->extent.height : 720u );
			lastSkirtMode = skirtMode;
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
		const glm::mat3 cRot = glm::mat3_cast( camOrientation );
		const glm::mat3 lRot = glm::mat3_cast( lensOrientation );
		glm::mat4 c2w( 1.0f );
		c2w[ 0 ] = glm::vec4( cRot[ 0 ] * macroSc, 0.0f );
		c2w[ 1 ] = glm::vec4( cRot[ 1 ] * macroSc, 0.0f );
		c2w[ 2 ] = glm::vec4( cRot[ 2 ] * macroSc, 0.0f );
		c2w[ 3 ] = glm::vec4( camPos, 1.0f );
		uint32_t thetaBits = 0u, phiBits = 0u, spreadBits = 0u;
		std::memcpy( &thetaBits, &sunTheta, sizeof( uint32_t ) );
		std::memcpy( &phiBits, &sunPhi, sizeof( uint32_t ) );
		std::memcpy( &spreadBits, &sunSpread, sizeof( uint32_t ) );
		gpuLensDescription_t packedLens{};
		if ( lensSimMode && lens ) {
			lens->filmSize = filmSz;
			lens->focusAdjust = simFocus;
			lens->apertureAdjust = simAp;
			packedLens = lens->packGpuDescription();
		}
		view3dUbo_t data{ glm::vec4( camPos, 1.0f ), glm::vec4( cRot[ 2 ], 0.0f ), glm::vec4( -cRot[ 0 ], 0.0f ), glm::vec4( cRot[ 1 ], 0.0f ), glm::vec4( target, bright ), glm::vec4( lRot[ 0 ], 0.0f ), glm::vec4( lRot[ 1 ], 0.0f ), glm::vec4( lRot[ 2 ], 0.0f ), { ext.width, ext.height, bvh.stats.nodeCount, bvh.stats.primCount }, { uint32_t( skirtMode ), uint32_t( renderMode ), sampleIdx, frame }, { thetaBits, spreadBits, lensSimMode ? 1u : 0u, phiBits }, c2w, packedLens };
		if ( lensSimMode && lens && !lens->interfaces.empty() && pupilLutDirty ) {
			pupilLutDirty = false;
			float maxH = 0.5f * glm::length( filmSz );
			float rSA = std::max( 0.5f, packedLens.rearElementSA );
			float rZ = packedLens.rearElementZ;
			for ( int b = 0; b < 256; ++b ) {
				float fh = maxH * ( float( b ) + 0.5f ) / 256.0f;
				float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
				for ( int iy = 0; iy <= 64; ++iy )
					for ( int ix = 0; ix <= 64; ++ix ) {
						float sx = -1.0f + 2.0f * float( ix ) / 64.0f, sy = -1.0f + 2.0f * float( iy ) / 64.0f;
						if ( sx * sx + sy * sy > 1.05f ) continue;
						glm::vec3 rp( 0.0f, fh, packedLens.totalSystemThickness );
						glm::vec3 rd = glm::normalize( glm::vec3( sx * rSA, sy * rSA, rZ ) - rp );
						bool ok = true;
						for ( int i = int( lens->interfaces.size() ) - 1; i >= 0; --i ) {
							const auto& itf = packedLens.interfaces[ i ];
							float sa = itf.semiAperture * ( itf.interfaceCode == 0 ? simAp : 1.0f );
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
							minX = std::min( minX, sx );
							maxX = std::max( maxX, sx );
							minY = std::min( minY, sy );
							maxY = std::max( maxY, sy );
						}
					}
				if ( minX <= maxX && minY <= maxY )
					data.pupilBounds[ b ] = { std::max( -1.0f, minX - 0.05f ), std::min( 1.0f, maxX + 0.05f ), std::max( -1.0f, minY - 0.05f ), std::min( 1.0f, maxY + 0.05f ) };
				else
					data.pupilBounds[ b ] = { 1.0f, -1.0f, 1.0f, -1.0f };
			}
			for ( int pass = 0; pass < 3; ++pass ) {
				glm::vec4 tmp[ 64 ];
				for ( int b = 0; b < 64; ++b )
					tmp[ b ] = data.pupilBounds[ b ];
				for ( int b = 1; b < 63; ++b ) {
					if ( tmp[ b - 1 ].x <= tmp[ b - 1 ].y && tmp[ b ].x <= tmp[ b ].y && tmp[ b + 1 ].x <= tmp[ b + 1 ].y ) {
						data.pupilBounds[ b ] = 0.25f * tmp[ b - 1 ] + 0.5f * tmp[ b ] + 0.25f * tmp[ b + 1 ];
					}
				}
			}
			std::memcpy( cachedPupilBounds, data.pupilBounds, sizeof( cachedPupilBounds ) );
		} else if ( lensSimMode ) {
			std::memcpy( data.pupilBounds, cachedPupilBounds, sizeof( cachedPupilBounds ) );
		}
		std::memcpy( ubo.info.pMappedData, &data, sizeof( data ) );
		if ( tsValid && tsPool != VK_NULL_HANDLE ) {
			uint64_t ts[ 2 ] = { 0, 0 };
			if ( vkGetQueryPoolResults( dev, tsPool, 0, 2, sizeof( ts ), ts, sizeof( uint64_t ), VK_QUERY_RESULT_64_BIT ) == VK_SUCCESS && ts[ 1 ] > ts[ 0 ] ) {
				float lastMs = float( double( ts[ 1 ] - ts[ 0 ] ) * double( vkCtx->timestampPeriod ) * 1e-6 );
				if ( lastMs > 0.05f ) {
					float scale = std::clamp( tileBudgetMs / lastMs, 0.5f, 1.8f );
					uint32_t maxTiles = std::max( 1u, uint32_t( tileList.size() ) );
					tilesPerBatch = std::clamp( uint32_t( std::round( float( tilesPerBatch ) * scale ) ), 2u, maxTiles );
				}
			}
		}
		uint32_t batchCount = ( renderMode == 1 && !tileList.empty() ) ? ( ( sampleIdx == 0u ) ? uint32_t( tileList.size() ) : std::min< uint32_t >( tilesPerBatch, uint32_t( tileList.size() ) ) ) : 0u;
		if ( batchCount > 0u && tileBuf.info.pMappedData ) {
			auto* dst = reinterpret_cast< glm::uvec4* >( tileBuf.info.pMappedData );
			for ( uint32_t b = 0; b < batchCount; ++b ) {
				uint32_t idx = ( tileOffset + b ) % uint32_t( tileList.size() );
				uint32_t tFlat = ( tileList[ idx ].y / TILE_SIZE ) * tilesW + ( tileList[ idx ].x / TILE_SIZE );
				dst[ b ] = { tileList[ idx ].x, tileList[ idx ].y, tileSamples[ tFlat ]++, 0u };
			}
			tileOffset = ( tileOffset + batchCount ) % uint32_t( tileList.size() );
		}
		if ( batchCount > 0u && accumImg.image != VK_NULL_HANDLE ) {
			vk::transitionImage( cmd, accumImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			vk::transitionImage( cmd, *drawImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
			vk::copyImage( cmd, accumImg.image, drawImg->image, ext, ext, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_FILTER_NEAREST );
			vk::transitionImage( cmd, accumImg, VK_IMAGE_LAYOUT_GENERAL );
			vk::transitionImage( cmd, *drawImg, VK_IMAGE_LAYOUT_GENERAL );
		}
		if ( auto* p = pipes->get( "Lens3dBvhView" ); p && p->descriptors.size() >= 3 ) {
			p->descriptors[ 1 ].size = bvh.nodeBytes();
			p->descriptors[ 2 ].size = bvh.primBytes();
			if ( tsPool != VK_NULL_HANDLE ) {
				vkCmdResetQueryPool( cmd, tsPool, 0, 2 );
				vkCmdWriteTimestamp2( cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, tsPool, 0 );
			}
			if ( batchCount > 0u )
				p->computeCfg.dispatch = [ batchCount ]( VkCommandBuffer c ) { vkCmdDispatch( c, 2u, 2u, batchCount ); };
			else
				p->computeCfg.dispatch = [ ext ]( VkCommandBuffer c ) { vkCmdDispatch( c, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1u ); };
			p->invoke( cmd, dev, alloc, seed, frame );
			if ( tsPool != VK_NULL_HANDLE ) {
				vkCmdWriteTimestamp2( cmd, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, tsPool, 1 );
				tsValid = true;
			}
		}
		vk::transitionImage( cmd, *drawImg, VK_IMAGE_LAYOUT_GENERAL );
		if ( depthImg && accumBindlessId != bindless::INVALID_HANDLE ) {
			if ( auto* dp = pipes->get( "Lens3dDepthBlit" ) ) {
				dp->rasterCfg.drawImage = drawImg;
				dp->rasterCfg.depthImage = depthImg;
				dp->pushConstants.param0 = accumBindlessId;
				dp->invoke( cmd, dev, alloc, seed, frame );
				vk::transitionImage( cmd, *drawImg, VK_IMAGE_LAYOUT_GENERAL );
				vk::transitionImage( cmd, *depthImg, VK_IMAGE_LAYOUT_GENERAL, true );
			}
		}
		if ( renderMode == 1 ) ++sampleIdx;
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
		if ( vkCtx && tileBuf.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( tileBuf );
			tileBuf = {};
		}
		if ( vkCtx && ubo.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( ubo );
			ubo = {};
		}
	}
};

#endif