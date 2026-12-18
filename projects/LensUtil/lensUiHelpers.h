// =============================================================================
// lensUiHelpers.h - Shared Prescription Table & System Stats UI Renderers
// =============================================================================
#ifndef LENSUIHELPERS_H
#define LENSUIHELPERS_H

#include "lens.h"
#include "win98Gui.h"
#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <string>

inline std::string formatLensSigned5( float val, bool allowInf = false ) {
	if ( allowInf && std::abs( val ) >= LENS_INF * 0.5f ) return "        INF";
	return fmt::format( "{}{:10.5f}", ( val < 0.0f ) ? '-' : ' ', std::abs( val ) );
}

inline void drawLensTableBox( win98Manager_t& mgr, textLayer_t* lyr, const lens_t& lens, int boxX, int boxY, int boxW, int boxH, int startRow, int col0, int selectedRow, uint32_t basePickId ) {
	if ( !lyr ) return;
	mgr.pushQuad( float( boxX ), float( boxY ), float( boxW ), float( boxH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, basePickId );
	lyr->writeString( { uint32_t( col0 ), uint32_t( startRow ) }, "  # |      Radius |   Thickness |   Semi-Aper |         IoR |        Abbe | Glass", { 165, 200, 245 } );
	lyr->writeString( { uint32_t( col0 ), uint32_t( startRow + 1 ) }, "----+-------------+-------------+-------------+-------------+-------------+----------", { 85, 95, 125 } );

	const int maxRows = std::max( 2, boxH / 16 );
	for ( int i = 0; i < int( lens.interfaces.size() ) && ( i + 2 ) < maxRows; ++i ) {
		const auto& itf = lens.interfaces[ i ];
		const int rowY = boxY + ( i + 2 ) * 16;
		const bool isSel = ( i == selectedRow );
		if ( isSel ) {
			mgr.pushQuad( float( boxX + 3 ), float( rowY ), float( boxW - 6 ), 16.0f, { 0.16f, 0.28f, 0.56f, 1.0f }, 0u, basePickId + 1u + uint32_t( i ) );
		}
		const std::string line = fmt::format( "{:>3} | {} | {} | {} | {} | {} | {}", i + 1, formatLensSigned5( itf.radius, true ), formatLensSigned5( itf.thickness ), formatLensSigned5( itf.semiAperture ), formatLensSigned5( itf.index ), itf.isAir ? "        AIR" : formatLensSigned5( itf.abbeNumber ), itf.glassType );
		const glm::ivec3 tc = isSel ? glm::ivec3{ 255, 255, 255 } : ( itf.isAir ? glm::ivec3{ 145, 165, 195 } : glm::ivec3{ 225, 232, 245 } );
		lyr->writeString( { uint32_t( col0 ), uint32_t( startRow + i + 2 ) }, line, tc );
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

#endif
