// =============================================================================
// lensUiHelpers.h - Shared Prescription Table & System Stats UI Renderers
// =============================================================================
#ifndef LENSUIHELPERS_H
#define LENSUIHELPERS_H

#include "lens.h"
#include "win98Gui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fmt/format.h>
#include <string>
#include <vector>

inline glm::vec3 getLensGroupColor( int groupIdx ) {
	static constexpr glm::vec3 PALETTE[ 8 ] = {
	    { 0.36f, 0.68f, 0.96f }, // Sky Blue
	    { 0.96f, 0.62f, 0.26f }, // Amber Orange
	    { 0.34f, 0.84f, 0.56f }, // Emerald Green
	    { 0.86f, 0.44f, 0.88f }, // Orchid Violet
	    { 0.96f, 0.82f, 0.28f }, // Warm Gold
	    { 0.28f, 0.86f, 0.88f }, // Cyan Teal
	    { 0.95f, 0.42f, 0.48f }, // Coral Rose
	    { 0.66f, 0.78f, 0.98f }  // Periwinkle
	};
	return ( PALETTE[ std::abs( groupIdx ) % 8 ] );
}

inline std::string formatLensSigned5( float val, bool allowInf = false ) {
	if ( allowInf && std::abs( val ) >= LENS_INF * 0.5f ) return ( "        INF" );
	return ( fmt::format( "{}{:10.5f}", ( val < 0.0f ) ? '-' : ' ', std::abs( val ) ) );
}

inline void drawLensTableBox( win98Manager_t& mgr, textLayer_t* lyr, const lens_t& lens, int boxX, int boxY, int boxW, int boxH, int startRow, int col0, int selectedRow, uint32_t basePickId ) {
	if ( !lyr ) return;
	mgr.pushQuad( float( boxX ), float( boxY ), float( boxW ), float( boxH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, basePickId );
	lyr->writeString( { uint32_t( col0 ), uint32_t( startRow ) }, "  # |      Radius |   Thickness |   Semi-Aper |         IoR |        Abbe | Glass", { 165, 200, 245 } );
	lyr->writeString( { uint32_t( col0 ), uint32_t( startRow + 1 ) }, "----+-------------+-------------+-------------+-------------+-------------+----------", { 85, 95, 125 } );

	const auto groups = lens.computeGroups();
	std::vector< int > ifaceToGroup( lens.interfaces.size(), -1 );
	for ( const auto& grp : groups ) {
		for ( int k = grp.firstInterface; k <= grp.lastInterface && k < int( ifaceToGroup.size() ); ++k ) {
			ifaceToGroup[ k ] = grp.groupIndex;
		}
	}

	const int maxRows = std::max( 2, boxH / 16 );
	for ( int i = 0; i < int( lens.interfaces.size() ) && ( i + 2 ) < maxRows; ++i ) {
		const auto& itf = lens.interfaces[ i ];
		const int rowY = boxY + ( i + 2 ) * 16;
		const bool isSel = ( i == selectedRow );
		const int grpIdx = ifaceToGroup[ i ];

		if ( isSel ) {
			mgr.pushQuad( float( boxX + 3 ), float( rowY ), float( boxW - 6 ), 16.0f, { 0.16f, 0.28f, 0.56f, 1.0f }, 0u, basePickId + 1u + uint32_t( i ) );
		} else if ( grpIdx >= 0 ) {
			const glm::vec3 gc = getLensGroupColor( grpIdx );
			mgr.pushQuad( float( boxX + 4 ), float( rowY + 2 ), 4.0f, 12.0f, { gc.r, gc.g, gc.b, 0.95f }, 0u, basePickId + 1u + uint32_t( i ) );
		}

		glm::ivec3 textCol{ 140, 155, 185 };
		if ( isSel ) {
			textCol = { 255, 255, 255 };
		} else if ( grpIdx >= 0 ) {
			const glm::vec3 gc = glm::mix( getLensGroupColor( grpIdx ), glm::vec3( 1.0f ), 0.22f );
			textCol = { int( gc.r * 255.0f ), int( gc.g * 255.0f ), int( gc.b * 255.0f ) };
		}

		const std::string line = fmt::format( "{:>3} | {} | {} | {} | {} | {} | {}", i + 1, formatLensSigned5( itf.radius, true ), formatLensSigned5( itf.thickness ), formatLensSigned5( itf.semiAperture ), formatLensSigned5( itf.index ), itf.isAir ? "        AIR" : formatLensSigned5( itf.abbeNumber ), itf.glassType );
		lyr->writeString( { uint32_t( col0 ), uint32_t( startRow + i + 2 ) }, line, textCol );
	}
}

inline void drawLensStatsBox( win98Manager_t& mgr, textLayer_t* lyr, const lens_t& lens, int winX, int boxX, int boxY, int boxW, int boxH, uint32_t topRow, uint32_t pickId ) {
	if ( !lyr ) return;
	const int statsCol = ( boxX - ( winX + 8 ) ) / 8 + 2;
	mgr.pushQuad( float( boxX ), float( boxY ), float( boxW ), float( boxH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, pickId );
	lyr->writeString( { uint32_t( statsCol ), topRow }, "SYSTEM STATS", { 165, 200, 245 } );
	lyr->writeString( { uint32_t( statsCol ), topRow + 1 }, "----------------------------", { 85, 95, 125 } );

	if ( lens.interfaces.empty() ) {
		lyr->writeString( { uint32_t( statsCol ), topRow + 3 }, "no system", { 160, 165, 185 } );
		return;
	}

	float totalThick = 0.0f;
	int glassCount = 0;
	bool prevAir = true;
	for ( const auto& itf : lens.interfaces ) {
		totalThick += itf.thickness;
		if ( prevAir && !itf.isAir ) ++glassCount;
		prevAir = itf.isAir;
	}

	const auto paraxial = lens.computeParaxialMetrics();
	auto putStatRow = [ & ]( uint32_t r, const char* lbl, const std::string& val, glm::ivec3 valCol ) {
		lyr->writeString( { uint32_t( statsCol ), r }, fmt::format( "{:<16}", lbl ), { 165, 200, 245 } );
		lyr->writeString( { uint32_t( statsCol + 16 ), r }, fmt::format( "{:>12}", val ), valCol );
	};

	putStatRow( topRow + 3, "Interfaces:", fmt::format( "{}", lens.interfaces.size() ), { 225, 232, 245 } );
	putStatRow( topRow + 4, "Elements:", fmt::format( "{}", glassCount ), { 225, 232, 245 } );
	lyr->writeString( { uint32_t( statsCol ), topRow + 6 }, "Total System", { 165, 200, 245 } );
	putStatRow( topRow + 7, "Thickness:", fmt::format( "{:.5f} mm", totalThick ), { 130, 235, 195 } );
	putStatRow( topRow + 9, "EFL:", paraxial.valid ? fmt::format( "{:.3f} mm", paraxial.efl ) : "n/a", { 245, 210, 120 } );
	putStatRow( topRow + 10, "BFL:", paraxial.valid ? fmt::format( "{:.3f} mm", paraxial.bfl ) : "n/a", { 245, 210, 120 } );
	putStatRow( topRow + 12, "Aperture:", paraxial.hasFNum ? fmt::format( "f/{:.2f}", paraxial.fNumber ) : "n/a", { 130, 225, 245 } );
}

#include "inputHandler.h"
#include <array>

struct glassRegionInfo_t {
	const char* code;
	glm::vec3 color;
	float labelVd;
	float labelNd;
	const char* family;
	const char* rangeStr;
	const char* notes;
};

struct glassLegend_t {
	static constexpr uint32_t MAP_W = 540u;
	static constexpr uint32_t MAP_H = 380u;

	static constexpr std::array< glassRegionInfo_t, 28 > REGIONS = { { { "A", { 0.90f, 0.66f, 0.78f }, 72.0f, 1.515f, "Borosilicate & Light Crowns (BK / K / ZK)", "nd: 1.49-1.54 | Vd: 62-90", "Standard low-index, low-dispersion optical crowns" }, { "B", { 0.84f, 0.74f, 0.92f }, 63.8f, 1.506f, "Zinc & Light Crowns (ZK / K)", "nd: 1.49-1.54 | Vd: 62-68", "Low-index crown transition near Abbe 65" }, { "C", { 0.80f, 0.86f, 0.97f }, 60.0f, 1.516f, "Crown / Crown-Flint Border (K / KF)", "nd: 1.49-1.54 | Vd: 58-62", "Moderate-dispersion crown glasses" }, { "D", { 0.72f, 0.82f, 0.96f }, 56.5f, 1.518f, "Crown Flint (KF)", "nd: 1.49-1.54 | Vd: 55-58", "Low-index crown-flint transition glasses" }, { "E", { 0.46f, 0.76f, 0.74f }, 52.2f, 1.528f, "Crown Flint & Light Barium (KF / BALF)", "nd: 1.51-1.56 | Vd: 50-55", "Bridge between crowns and light flints" }, { "F", { 0.40f, 0.74f, 0.58f }, 47.4f, 1.542f, "Extra-Light Flint (LLF)", "nd: 1.53-1.58 | Vd: 45-50", "Low-index flint elements for doublet pairing" }, { "G", { 0.42f, 0.76f, 0.46f }, 42.5f, 1.560f, "Light Flint (LF)", "nd: 1.55-1.60 | Vd: 40-45", "Classic light flint glass family" }, { "H", { 0.46f, 0.80f, 0.34f }, 37.3f, 1.602f, "Flint (F)", "nd: 1.58-1.65 | Vd: 35-40", "Standard flint glasses with higher dispersion" }, { "I", { 0.62f, 0.92f, 0.42f }, 32.4f, 1.675f, "Dense Flint (SF)", "nd: 1.62-1.74 | Vd: 28-35", "High-dispersion flint for strong chromatic correction" }, { "J", { 0.98f, 0.94f, 0.36f }, 27.2f, 1.760f, "Very Dense Flint (SF / N-SF)", "nd: 1.72-2.00 | Vd: 18-28", "Extreme dispersion & high refractive index flints" }, { "K", { 0.32f, 0.46f, 0.78f }, 57.2f, 1.550f, "Barium Light Crown (BALF / BAK)", "nd: 1.54-1.56 | Vd: 55-62", "Medium-index crown-flint boundary" }, { "L", { 0.42f, 0.52f, 0.82f }, 56.4f, 1.576f, "Barium Crown (BAK)", "nd: 1.56-1.60 | Vd: 55-60", "Higher index than BK with low dispersion" }, { "M", { 0.34f, 0.60f, 0.56f }, 52.4f, 1.575f, "Barium Flint (BAF / BALF)", "nd: 1.55-1.60 | Vd: 50-55", "Balanced index and medium dispersion" }, { "N", { 0.34f, 0.58f, 0.50f }, 46.5f, 1.636f, "Barium Flint (BAF)", "nd: 1.60-1.70 | Vd: 43-50", "High-index barium flint for achromatic doublets" }, { "O", { 0.32f, 0.56f, 0.24f }, 38.0f, 1.675f, "Dense Barium Flint (BASF)", "nd: 1.60-1.74 | Vd: 32-43", "High index with moderate-to-high dispersion" }, { "P", { 0.89f, 0.38f, 0.92f }, 67.2f, 1.588f, "Phosphate & Dense Crown (PK / PSK)", "nd: 1.54-1.63 | Vd: 62-90", "Low dispersion with anomalous partial dispersion" }, { "Q", { 0.16f, 0.28f, 0.68f }, 58.6f, 1.608f, "Dense Barium Crown (SK)", "nd: 1.56-1.65 | Vd: 55-62", "High-index, low-dispersion crown workhorse" }, { "R", { 0.28f, 0.48f, 0.76f }, 52.5f, 1.634f, "Extra-Dense Barium Crown (SSK)", "nd: 1.60-1.67 | Vd: 50-55", "High index with relatively high Abbe number" }, { "S", { 0.14f, 0.22f, 0.66f }, 57.2f, 1.716f, "Lanthanum Crown (LAK)", "nd: 1.63-1.75 | Vd: 50-90", "Rare-earth high-index, low-dispersion crowns" }, { "T", { 0.24f, 0.40f, 0.18f }, 39.2f, 1.766f, "Lanthanum Flint (LAF)", "nd: 1.68-1.81 | Vd: 30-50", "High-index lanthanum flints for fast lenses" }, { "U", { 0.52f, 0.40f, 0.20f }, 38.5f, 1.902f, "Dense Lanthanum / Niobium Flint (LASF)", "nd: 1.75-2.00 | Vd: 20-50", "Ultra-high index for compact, low-curvature elements" }, { "V", { 0.09f, 0.12f, 0.46f }, 67.2f, 1.880f, "Dense Lanthanum Crown (LASF / LAK)", "nd: 1.75-2.00 | Vd: 50-90", "Extreme refractive index with low dispersion" }, { "W", { 0.91f, 0.84f, 0.96f }, 67.2f, 1.470f, "Fluorite & Fluorocrown (FK / CaF2)", "nd: 1.45-1.49 | Vd: 62-90", "Ultra-low index & dispersion; apochromatic correction" }, { "X", { 0.80f, 0.85f, 0.96f }, 58.2f, 1.470f, "Low-Index Fluorocrown (FK / TiK)", "nd: 1.45-1.49 | Vd: 55-62", "Low refractive index specialty crown region" }, { "Y", { 0.82f, 0.96f, 0.94f }, 52.5f, 1.478f, "Low-Index Crown-Flint (TiK / KF)", "nd: 1.45-1.52 | Vd: 50-55", "Specialty low-index, medium-dispersion region" }, { "Z", { 0.80f, 0.95f, 0.84f }, 45.0f, 1.490f, "Low-Index Flint / Titanium (TiF)", "nd: 1.45-1.56 | Vd: 40-50", "Lightweight, low-index flint region" }, { "AA", { 0.82f, 0.96f, 0.76f }, 34.0f, 1.535f, "High-Dispersion Low-Index Domain", "nd: 1.45-1.65 | Vd: 15-40", "Specialty / non-standard low-index high-dispersion" }, { "BB", { 0.98f, 0.97f, 0.84f }, 22.0f, 1.780f, "Extreme High-Dispersion Domain", "nd: 1.65-2.00 | Vd: 15-26", "Ultra-high dispersion specialty optical media" } } };

	vulkanContext_t* vkCtx = nullptr;
	bindlessRegistry_t* bindless = nullptr;
	pipelineManager_t* pipes = nullptr;
	allocatedImage_t mapImg{};
	allocatedImage_t pickImg{};
	allocatedBuffer_t pickStage{};
	allocatedBuffer_t markerUbo{};
	bool hasExternalMarker = false;
	float extMarkerVd = 0.0f;
	float extMarkerNd = 0.0f;
	std::string extGlassLabel;
	uint32_t mapTexId = bindless::INVALID_HANDLE;
	uint32_t pickTexId = bindless::INVALID_HANDLE;
	int hoveredRegion = -1;
	int lastRenderedHover = -2;
	bool dirty = true;
	glm::ivec4 mapRectPx{ 0, 0, 0, 0 };
	ivec2 localSamplePx{ -1, -1 };

	void init( vulkanContext_t& ctx, bindlessRegistry_t& reg, pipelineManager_t& pipelines, win98Manager_t& mgr ) {
		vkCtx = &ctx;
		bindless = &reg;
		pipes = &pipelines;

		markerUbo = vkCtx->createBuffer( sizeof( glm::vec4 ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "GlassLegendMarkerUBO" );
		mapImg = vkCtx->createImage( { MAP_W, MAP_H, 1 }, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "GlassLegendColor" );
		pickImg = vkCtx->createImage( { MAP_W, MAP_H, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "GlassLegendPick" );
		pickStage = vkCtx->createBuffer( 32, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU, "GlassLegendPickStage" );
		mapTexId = bindless->registerSampledImage( mapImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		pickTexId = bindless->registerSampledUintImage( pickImg.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );

		rasterConfig_t cfg{};
		cfg.name = "LensGlassLegend";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/fullscreen.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/glassLegend.frag";
		cfg.drawImage = &mapImg;
		cfg.pickImage = &pickImg;
		cfg.clearColor = true;
		cfg.clearPick = true;
		cfg.depthTest = false;
		cfg.depthWrite = false;
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( glm::vec4 ), 0, [ this ]() { return ( resource_t( markerUbo.buffer ) ); } } };
		cfg.dispatch = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
		pipelines.add( cfg );

		win98Window_t win{};
		win.id = "glassLegendWin";
		win.title = "Abbe Glass Color Legend (A - BB)";
		win.x = 440;
		win.y = 90;
		win.w = 620;
		win.h = 520;
		win.minW = 620;
		win.minH = 520;
		win.visible = false;
		win.closeable = true;
		win.resizable = false;
		win.dragTitleOnly = true;
		win.customDraw = [ this ]( win98Manager_t& m, textLayer_t* l ) { draw( m, l ); };
		mgr.addWindow( std::move( win ) );
	}

	bool isVisible( win98Manager_t& mgr ) const {
		if ( auto* w = mgr.getWindow( "glassLegendWin" ) ) return w->visible;
		return false;
	}

	void setVisible( win98Manager_t& mgr, bool show ) {
		if ( auto* w = mgr.getWindow( "glassLegendWin" ) ) {
			w->visible = show;
			if ( show ) {
				dirty = true;
				for ( size_t i = 0; i < mgr.windows.size(); ++i ) {
					if ( mgr.windows[ i ].id == "glassLegendWin" ) {
						mgr.bringToFront( int( i ) );
						break;
					}
				}
			} else {
				hoveredRegion = -1;
				localSamplePx = { -1, -1 };
			}
		}
	}

	static int findRegionForVdNd( float vd, float nd ) {
		static constexpr glm::vec2 VERTS[ 127 ] = { { 90.0f, 1.49f }, { 68.0f, 1.49f }, { 62.0f, 1.54f }, { 90.0f, 1.54f }, { 68.0f, 1.49f }, { 62.0f, 1.49f }, { 62.0f, 1.54f }, { 62.0f, 1.49f }, { 58.0f, 1.495f }, { 58.0f, 1.54f }, { 62.0f, 1.54f }, { 58.0f, 1.495f }, { 55.0f, 1.50f }, { 55.0f, 1.54f }, { 58.0f, 1.54f }, { 55.0f, 1.50f }, { 50.0f, 1.515f }, { 50.0f, 1.55f }, { 55.0f, 1.54f }, { 50.0f, 1.515f }, { 45.0f, 1.532f }, { 45.0f, 1.565f }, { 50.0f, 1.55f }, { 45.0f, 1.532f }, { 40.0f, 1.55f }, { 40.0f, 1.585f }, { 45.0f, 1.565f }, { 40.0f, 1.55f }, { 35.0f, 1.605f }, { 35.0f, 1.65f }, { 40.0f, 1.585f }, { 35.0f, 1.605f }, { 30.0f, 1.68f }, { 30.0f, 1.74f }, { 35.0f, 1.65f }, { 30.0f, 1.68f }, { 25.0f, 1.77f }, { 18.0f, 2.00f }, { 20.0f, 2.00f }, { 26.0f, 1.81f }, { 30.0f, 1.74f }, { 62.0f, 1.54f }, { 55.0f, 1.54f }, { 55.0f, 1.56f }, { 60.0f, 1.56f }, { 60.0f, 1.56f }, { 55.0f, 1.56f }, { 55.0f, 1.60f }, { 55.0f, 1.54f }, { 50.0f, 1.55f }, { 50.0f, 1.60f }, { 55.0f, 1.60f }, { 55.0f, 1.56f }, { 50.0f, 1.55f }, { 45.0f, 1.565f }, { 43.0f, 1.575f }, { 43.0f, 1.71f }, { 50.0f, 1.675f }, { 43.0f, 1.575f }, { 40.0f, 1.585f }, { 35.0f, 1.65f }, { 30.0f, 1.74f }, { 35.0f, 1.74f }, { 43.0f, 1.71f }, { 90.0f, 1.54f }, { 62.0f, 1.54f }, { 62.0f, 1.63f }, { 90.0f, 1.63f }, { 62.0f, 1.54f }, { 60.0f, 1.56f }, { 55.0f, 1.60f }, { 55.0f, 1.655f }, { 62.0f, 1.63f }, { 55.0f, 1.60f }, { 50.0f, 1.60f }, { 50.0f, 1.675f }, { 55.0f, 1.655f }, { 90.0f, 1.63f }, { 62.0f, 1.63f }, { 55.0f, 1.655f }, { 50.0f, 1.675f }, { 50.0f, 1.75f }, { 90.0f, 1.75f }, { 50.0f, 1.675f }, { 43.0f, 1.71f }, { 35.0f, 1.74f }, { 30.0f, 1.74f }, { 26.0f, 1.81f }, { 39.0f, 1.81f }, { 50.0f, 1.75f }, { 50.0f, 1.75f }, { 39.0f, 1.81f }, { 26.0f, 1.81f }, { 20.0f, 2.00f }, { 50.0f, 2.00f }, { 90.0f, 1.75f }, { 50.0f, 1.75f }, { 50.0f, 2.00f }, { 90.0f, 2.00f }, { 90.0f, 1.45f }, { 62.0f, 1.45f }, { 62.0f, 1.49f }, { 90.0f, 1.49f }, { 62.0f, 1.45f }, { 55.0f, 1.45f }, { 55.0f, 1.50f }, { 62.0f, 1.49f }, { 55.0f, 1.45f }, { 50.0f, 1.45f }, { 50.0f, 1.515f }, { 55.0f, 1.50f }, { 50.0f, 1.45f }, { 40.0f, 1.45f }, { 40.0f, 1.55f }, { 50.0f, 1.515f }, { 40.0f, 1.45f }, { 15.0f, 1.45f }, { 15.0f, 1.65f }, { 32.0f, 1.65f }, { 35.0f, 1.605f }, { 40.0f, 1.55f }, { 32.0f, 1.65f }, { 15.0f, 1.65f }, { 15.0f, 2.00f }, { 18.0f, 2.00f }, { 25.0f, 1.77f }, { 30.0f, 1.68f } };
		static constexpr glm::ivec2 RANGES[ 28 ] = { { 0, 4 }, { 4, 3 }, { 7, 4 }, { 11, 4 }, { 15, 4 }, { 19, 4 }, { 23, 4 }, { 27, 4 }, { 31, 4 }, { 35, 6 }, { 41, 4 }, { 45, 3 }, { 48, 5 }, { 53, 5 }, { 58, 6 }, { 64, 4 }, { 68, 5 }, { 73, 4 }, { 77, 6 }, { 83, 7 }, { 90, 5 }, { 95, 4 }, { 99, 4 }, { 103, 4 }, { 107, 4 }, { 111, 4 }, { 115, 6 }, { 121, 6 } };
		for ( int r = 0; r < 28; ++r ) {
			bool inside = false;
			const int s = RANGES[ r ].x;
			const int n = RANGES[ r ].y;
			for ( int i = 0, j = n - 1; i < n; j = i++ ) {
				const glm::vec2 vi = VERTS[ s + i ];
				const glm::vec2 vj = VERTS[ s + j ];
				if ( ( ( vi.y > nd ) != ( vj.y > nd ) ) && ( vd < ( vj.x - vi.x ) * ( nd - vi.y ) / ( vj.y - vi.y ) + vi.x ) ) {
					inside = !inside;
				}
			}
			if ( inside ) return r;
		}
		return -1;
	}

	void setExternalGlassHover( bool active, float vd = 0.0f, float nd = 0.0f, const std::string& glassName = "" ) {
		const bool changed = ( active != hasExternalMarker ) || ( active && ( std::abs( vd - extMarkerVd ) > 1e-4f || std::abs( nd - extMarkerNd ) > 1e-5f || glassName != extGlassLabel ) );
		hasExternalMarker = active;
		extMarkerVd = vd;
		extMarkerNd = nd;
		extGlassLabel = glassName;
		if ( changed ) dirty = true;
	}

	void toggle( win98Manager_t& mgr ) { setVisible( mgr, !isVisible( mgr ) ); }

	void update( win98Manager_t& mgr, const inputHandler_t& input ) {
		if ( !isVisible( mgr ) ) {
			hoveredRegion = -1;
			localSamplePx = { -1, -1 };
			return;
		}
		if ( pickStage.info.pMappedData && localSamplePx.x >= 0 ) {
			uint32_t picked = 0u;
			std::memcpy( &picked, pickStage.info.pMappedData, sizeof( uint32_t ) );
			hoveredRegion = ( picked >= 1u && picked <= 28u ) ? int( picked - 1u ) : -1;
		} else {
			hoveredRegion = -1;
		}
		if ( hoveredRegion != lastRenderedHover ) {
			dirty = true;
		}

		const ivec2 mp = input.getMousePos();
		if ( mapRectPx.z > 0 && mapRectPx.w > 0 && mp.x >= mapRectPx.x && mp.x < mapRectPx.x + mapRectPx.z && mp.y >= mapRectPx.y && mp.y < mapRectPx.y + mapRectPx.w ) {
			const float u = float( mp.x - mapRectPx.x ) / float( mapRectPx.z );
			const float v = float( mp.y - mapRectPx.y ) / float( mapRectPx.w );
			localSamplePx.x = std::clamp( int( u * float( MAP_W ) ), 0, int( MAP_W ) - 1 );
			localSamplePx.y = std::clamp( int( v * float( MAP_H ) ), 0, int( MAP_H ) - 1 );
		} else {
			localSamplePx = { -1, -1 };
			hoveredRegion = -1;
		}
	}

	void renderGpu( VkCommandBuffer cmd, VkDevice device, descriptorAllocator_t& alloc, uint32_t seed, uint32_t frame ) {
		if ( mapImg.image == VK_NULL_HANDLE || !pipes ) return;
		if ( markerUbo.info.pMappedData ) {
			glm::vec4 mData{ extMarkerVd, extMarkerNd, hasExternalMarker ? 1.0f : 0.0f, 0.0f };
			std::memcpy( markerUbo.info.pMappedData, &mData, sizeof( mData ) );
		}
		if ( dirty || frame < 4u ) {
			if ( auto* pipe = pipes->get( "LensGlassLegend" ) ) {
				pipe->pushConstants.param0 = ( hoveredRegion >= 0 && hoveredRegion < 28 ) ? uint32_t( hoveredRegion ) : 0xFFFFu;
				pipe->pushConstants.param1 = ( MAP_W & 0xFFFFu ) | ( ( MAP_H & 0xFFFFu ) << 16u );
				pipe->invoke( cmd, device, alloc, seed, frame );
				vk::transitionImage( cmd, mapImg, VK_IMAGE_LAYOUT_GENERAL );
				vk::transitionImage( cmd, pickImg, VK_IMAGE_LAYOUT_GENERAL );
				lastRenderedHover = hoveredRegion;
				dirty = false;
			}
		}
		if ( localSamplePx.x >= 0 && localSamplePx.y >= 0 && pickStage.buffer != VK_NULL_HANDLE ) {
			vk::transitionImage( cmd, pickImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			VkBufferImageCopy reg{};
			reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
			reg.imageOffset = { localSamplePx.x, localSamplePx.y, 0 };
			reg.imageExtent = { 1, 1, 1 };
			vkCmdCopyImageToBuffer( cmd, pickImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pickStage.buffer, 1, &reg );
			vk::transitionImage( cmd, pickImg, VK_IMAGE_LAYOUT_GENERAL );
		}
	}
	void draw( win98Manager_t& mgr, textLayer_t* lyr ) {
		auto* w = mgr.getWindow( "glassLegendWin" );
		if ( !w || !w->visible || !lyr ) return;
		const int yAxisW = 46;
		const int mapX = w->x + 14 + yAxisW;
		const int mapY = w->y + 36;
		const int mapW = int( MAP_W );
		const int mapH = int( MAP_H );
		mapRectPx = { mapX, mapY, mapW, mapH };
		// Y-axis refractive index ticks (2.00 down to 1.45)
		const char* ndLabels[ 12 ] = { "2.00", "1.95", "1.90", "1.85", "1.80", "1.75", "1.70", "1.65", "1.60", "1.55", "1.50", "1.45" };
		for ( int t = 0; t < 12; ++t ) {
			const int py = mapY + int( std::round( float( t ) / 11.0f * float( mapH - 16 ) ) );
			const int row = std::max( 0, ( py - ( w->y + 8 ) + 4 ) / 16 );
			lyr->writeString( { 1, uint32_t( row ) }, ndLabels[ t ], { 15, 18, 26 } );
		}
		// Render GPU-rasterized Abbe polygon diagram
		mgr.pushQuad( float( mapX - 2 ), float( mapY - 2 ), float( mapW + 4 ), float( mapH + 4 ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 19u );
		if ( mapTexId != bindless::INVALID_HANDLE ) {
			mgr.quads.push_back( win98Quad_t::makeTextured( { float( mapX ), float( mapY ), float( mapW ), float( mapH ) }, w->basePickId + 20u, mapTexId, pickTexId ) );
		}
		// X-axis Abbe number ticks (90 down to 15)
		const int xTickY = mapY + mapH + 2;
		const int xTickRow = std::max( 0, ( xTickY - ( w->y + 8 ) + 4 ) / 16 );
		for ( int vd = 90; vd >= 15; vd -= 5 ) {
			const float u = ( 90.0f - float( vd ) ) / ( 90.0f - 15.0f );
			const int px = mapX + int( std::round( u * float( mapW ) ) ) - 8;
			const int col = std::max( 0, ( px - ( w->x + 8 ) + 4 ) / 8 );
			lyr->writeString( { uint32_t( col ), uint32_t( xTickRow ) }, fmt::format( "{}", vd ), { 15, 18, 26 } );
		}
		// Bottom hover info readout box
		const int infoX = w->x + 14;
		const int infoY = xTickY + 18;
		const int infoW = w->w - 28;
		const int infoH = std::max( 68, ( w->y + w->h - 12 ) - infoY );
		mgr.pushQuad( float( infoX ), float( infoY ), float( infoW ), float( infoH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 25u );
		uint32_t curRow = uint32_t( std::max( 0, ( infoY - ( w->y + 8 ) + 6 ) / 16 ) );
		const uint32_t maxCols = uint32_t( std::max( 20, ( infoW - 16 ) / 8 ) );
		const uint32_t maxRow = uint32_t( std::max( int( curRow ), ( infoY + infoH - 16 - ( w->y + 8 ) ) / 16 ) );
		auto writeWrapped = [ & ]( const std::string& txt, glm::ivec3 col ) {
			size_t pos = 0;
			while ( pos < txt.size() && curRow <= maxRow ) {
				size_t take = std::min< size_t >( maxCols, txt.size() - pos );
				if ( pos + take < txt.size() ) {
					size_t sp = txt.rfind( ' ', pos + take );
					if ( sp != std::string::npos && sp > pos ) take = sp - pos;
				}
				lyr->writeString( { 2, curRow++ }, txt.substr( pos, take ), col );
				pos += take;
				while ( pos < txt.size() && txt[ pos ] == ' ' )
					++pos;
			}
		};
		const int activeReg = ( hoveredRegion >= 0 && hoveredRegion < 28 ) ? hoveredRegion : ( hasExternalMarker ? findRegionForVdNd( extMarkerVd, extMarkerNd ) : -1 );
		if ( activeReg >= 0 && activeReg < 28 ) {
			const auto& reg = REGIONS[ activeReg ];
			const glm::vec3 tint = glm::mix( reg.color, glm::vec3( 1.0f ), 0.30f );
			writeWrapped( fmt::format( "Region [{}]: {} ({})", reg.code, reg.family, reg.rangeStr ), { int( tint.r * 255.0f ), int( tint.g * 255.0f ), int( tint.b * 255.0f ) } );
			if ( hasExternalMarker )
				writeWrapped( fmt::format( "Element: {} (nd={:.4f}, Vd={:.2f}) | {}", extGlassLabel.empty() ? "Glass" : extGlassLabel, extMarkerNd, extMarkerVd, reg.notes ), { 255, 220, 145 } );
			else
				writeWrapped( reg.notes, { 215, 222, 238 } );
		} else {
			writeWrapped( "Hover any glass region polygon (A - BB) to inspect:", { 165, 200, 245 } );
			writeWrapped( "Schott/Ohara glass families & (nd, Vd) bounds [Esc: Dismiss]", { 185, 195, 215 } );
		}
	}
	void shutdown() {
		if ( pickTexId != bindless::INVALID_HANDLE && bindless ) {
			bindless->unregisterSampledUintImage( pickTexId );
			pickTexId = bindless::INVALID_HANDLE;
		}
		if ( mapTexId != bindless::INVALID_HANDLE && bindless ) {
			bindless->unregisterSampledImage( mapTexId );
			mapTexId = bindless::INVALID_HANDLE;
		}
		if ( vkCtx && mapImg.image != VK_NULL_HANDLE ) {
			vkCtx->destroyImage( mapImg );
			mapImg = {};
		}
		if ( vkCtx && pickImg.image != VK_NULL_HANDLE ) {
			vkCtx->destroyImage( pickImg );
			pickImg = {};
		}
		if ( vkCtx && markerUbo.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( markerUbo );
			markerUbo = {};
		}
		if ( vkCtx && pickStage.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( pickStage );
			pickStage = {};
		}
	}
};
struct lensRowEditor_t {
	lens_t* lens = nullptr;
	win98Manager_t* gui = nullptr;
	int editRow = -1;
	std::function< void() > onChanged;

	void init( win98Manager_t& mgr, lens_t& targetLens, std::function< void() > cb ) {
		gui = &mgr;
		lens = &targetLens;
		onChanged = std::move( cb );
		win98Window_t w{ "lensEditRowWin", "Edit Interface", 520, 180, 310, 420, false, true, false, false };
		auto addF = [ & ]( const char* id, const char* lbl ) {
			w.elements.push_back( { std::string( id ) + "_lbl", lbl, "", win98ElemType_e::LABEL } );
			w.elements.push_back( { id, "", "", win98ElemType_e::TEXT_INPUT } );
		};
		addF( "edRadius", "Radius (mm, or inf):" );
		addF( "edThick", "Thickness (mm):" );
		addF( "edSemiAp", "Semi-Aperture (mm):" );
		addF( "edIor", "IoR (1.0003 = Air):" );
		addF( "edAbbe", "Abbe Number (Vd):" );
		addF( "edGlass", "Glass Type:" );
		w.elements.push_back( { "btnEdApply", "Apply Changes", "", win98ElemType_e::BUTTON } );
		gui->addWindow( std::move( w ) );
		gui->bindButton( "lensEditRowWin", "btnEdApply", [ this ]() { apply(); } );
	}
	void openRow( int row ) {
		if ( !gui || !lens || row < 0 || row >= int( lens->interfaces.size() ) ) return;
		editRow = row;
		const auto& itf = lens->interfaces[ row ];
		gui->setString( "lensEditRowWin", "edRadius", ( std::abs( itf.radius ) >= LENS_INF * 0.5f ) ? "inf" : fmt::format( "{:.5f}", itf.radius ) );
		gui->setString( "lensEditRowWin", "edThick", fmt::format( "{:.5f}", itf.thickness ) );
		gui->setString( "lensEditRowWin", "edSemiAp", fmt::format( "{:.5f}", itf.semiAperture ) );
		gui->setString( "lensEditRowWin", "edIor", fmt::format( "{:.5f}", itf.index ) );
		gui->setString( "lensEditRowWin", "edAbbe", fmt::format( "{:.5f}", itf.abbeNumber ) );
		gui->setString( "lensEditRowWin", "edGlass", itf.glassType );
		if ( auto* win = gui->getWindow( "lensEditRowWin" ) ) {
			win->title = fmt::format( "Edit Interface #{}", row + 1 );
			win->visible = true;
		}
		gui->bringToFront( int( gui->windows.size() ) - 1 );
	}
	void apply();
};
inline void lensRowEditor_t::apply() {
	if ( !gui || !lens || editRow < 0 || editRow >= int( lens->interfaces.size() ) ) return;
	auto parseF = []( const std::string& raw, float& out, bool infOk ) -> bool {
		std::string s;
		for ( unsigned char ch : raw )
			if ( !std::isspace( ch ) ) s.push_back( char( std::tolower( ch ) ) );
		if ( s.empty() ) return false;
		if ( infOk && ( s == "inf" || s == "+inf" ) ) {
			out = LENS_INF;
			return true;
		}
		if ( infOk && s == "-inf" ) {
			out = -LENS_INF;
			return true;
		}
		char* end = nullptr;
		float v = std::strtof( s.c_str(), &end );
		if ( end == s.c_str() || *end != '\0' || !std::isfinite( v ) ) return false;
		out = v;
		return true;
	};
	auto& itf = lens->interfaces[ editRow ];
	float r = itf.radius, t = itf.thickness, sa = itf.semiAperture, ior = itf.index, ab = itf.abbeNumber;
	if ( !parseF( gui->getString( "lensEditRowWin", "edRadius" ), r, true ) ) return;
	if ( !parseF( gui->getString( "lensEditRowWin", "edThick" ), t, false ) ) return;
	if ( !parseF( gui->getString( "lensEditRowWin", "edSemiAp" ), sa, false ) ) return;
	if ( !parseF( gui->getString( "lensEditRowWin", "edIor" ), ior, false ) ) return;
	if ( !parseF( gui->getString( "lensEditRowWin", "edAbbe" ), ab, false ) ) return;
	std::string g = gui->getString( "lensEditRowWin", "edGlass" );
	std::string gLow = g;
	for ( char& ch : gLow )
		ch = char( std::tolower( static_cast< unsigned char >( ch ) ) );
	itf.radius = r;
	itf.thickness = t;
	itf.semiAperture = sa;
	itf.index = ior;
	itf.abbeNumber = ab;
	itf.glassType = g;
	itf.isAir = ( gLow == "air" ) || ( ( std::abs( ior - 1.0003f ) <= 1e-4f || std::abs( ior - 1.0f ) <= 1e-5f ) && g.empty() );
	if ( auto* win = gui->getWindow( "lensEditRowWin" ) ) win->visible = false;
	if ( onChanged ) onChanged();
}
#endif
