#ifndef CODEINSPECTOR_H
#define CODEINSPECTOR_H

#include "hyperbolicGraph.h"
#include "inputHandler.h"
#include "textRenderer.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <string>
#include <vector>

struct codeFileTab_t {
	std::string fileName;
	std::string relPath;
	std::vector< std::string > lines;
	int scrollY = 0;
	int scrollX = 0;
};

struct codeTabHit_t {
	int tabIndex = -1;
	int colStart = 0;
	int colEnd   = 0;
};

struct codeInspector_t {
	bool visible	  = false;
	bool resizing	  = false;
	bool edgeHovered  = false;
	float leftRatio	  = 0.56f;
	int activeTab	  = 0;
	int hoveredTab	  = -1;
	int tabScrollCols = 0;
	int maxTabScroll  = 0;
	float wheelAccumY = 0.0f;
	uint32_t viewW	  = 48;
	uint32_t viewH	  = 24;
	glm::ivec4 boxCells{ 0, 0, 0, 0 };
	std::vector< codeTabHit_t > tabHits;
	walrusTheme_t theme{};

	std::string title = "Userspace Source";
	std::vector< codeFileTab_t > tabs;

	static std::string expandTabs( const std::string& raw ) {
		std::string expanded;
		expanded.reserve( raw.size() + 8 );
		for ( unsigned char ch : raw ) {
			if ( ch == '\t' )
				expanded.append( "    " );
			else if ( ch >= 32 )
				expanded.push_back( char( ch ) );
		}
		return ( expanded );
	}

	void loadFiles( const std::string& displayTitle, const std::vector< std::string >& relativePaths ) {
		title	      = displayTitle;
		activeTab     = 0;
		hoveredTab    = -1;
		tabScrollCols = 0;
		tabs.clear();
		for ( const auto& relPath : relativePaths ) {
			std::filesystem::path fullPath = std::filesystem::path( PROJECT_ROOT_DIR ) / relPath;
			std::ifstream inFile( fullPath, std::ios::binary );
			if ( !inFile.is_open() ) continue;
			codeFileTab_t tabEntry{};
			tabEntry.relPath  = relPath;
			tabEntry.fileName = fullPath.filename().string();
			std::string rawLine;
			while ( std::getline( inFile, rawLine ) ) {
				if ( !rawLine.empty() && rawLine.back() == '\r' ) rawLine.pop_back();
				tabEntry.lines.push_back( expandTabs( rawLine ) );
			}
			tabs.push_back( std::move( tabEntry ) );
		}
	}

	void clampActiveScroll() {
		if ( tabs.empty() ) return;
		activeTab      = std::clamp( activeTab, 0, int( tabs.size() ) - 1 );
		auto& curTab   = tabs[ activeTab ];
		int maxY       = std::max( 0, int( curTab.lines.size() ) - int( viewH ) );
		curTab.scrollY = std::clamp( curTab.scrollY, 0, maxY );
		int maxX       = 0;
		for ( const auto& rowLine : curTab.lines )
			maxX = std::max( maxX, int( rowLine.size() ) - int( viewW ) );
		curTab.scrollX = std::clamp( curTab.scrollX, 0, std::max( 0, maxX ) );
	}

	bool isMouseOnEdge( const inputHandler_t& input ) const {
		if ( !visible || boxCells.z <= boxCells.x ) return ( false );
		ivec2 mousePx = input.getMousePos();
		int edgePx    = boxCells.x * 8 + 4;
		int cellY     = mousePx.y / 16;
		return ( std::abs( mousePx.x - edgePx ) <= 12 && cellY >= boxCells.y && cellY <= boxCells.w );
	}

	bool isMouseInside( const inputHandler_t& input ) const {
		if ( !visible || boxCells.z <= boxCells.x ) return ( false );
		ivec2 mousePx = input.getMousePos();
		int cellX     = mousePx.x / 8;
		int cellY     = mousePx.y / 16;
		return ( cellX >= boxCells.x && cellX <= boxCells.z && cellY >= boxCells.y && cellY <= boxCells.w );
	}
	void update( const inputHandler_t& input, bool consoleOpen ) {
		if ( consoleOpen || tabs.empty() ) {
			resizing    = false;
			edgeHovered = false;
			hoveredTab  = -1;
			return;
		}
		if ( input.getState4( KEY_C ) == KEYSTATE_RISING && !input.ctrlHeld() ) {
			visible	 = !visible;
			resizing = false;
			return;
		}
		if ( !visible ) return;

		ivec2 mousePx	= input.getMousePos();
		int cellX	= mousePx.x / 8;
		int cellY	= mousePx.y / 16;
		int tabBarRow	= boxCells.y + 1;
		bool overTabBar = ( boxCells.z > boxCells.x && cellY == tabBarRow && cellX > boxCells.x && cellX < boxCells.z );

		hoveredTab = -1;
		if ( overTabBar ) {
			for ( const auto& hit : tabHits ) {
				if ( cellX >= hit.colStart && cellX <= hit.colEnd ) {
					hoveredTab = hit.tabIndex;
					break;
				}
			}
		}

		int leftBtn = input.getState4( MOUSE_BUTTON_LEFT );
		if ( leftBtn == KEYSTATE_FALLING || leftBtn == KEYSTATE_OFF ) resizing = false;
		edgeHovered = resizing || isMouseOnEdge( input );
		if ( leftBtn == KEYSTATE_RISING ) {
			if ( hoveredTab >= 0 && hoveredTab < int( tabs.size() ) ) {
				activeTab = hoveredTab;
				clampActiveScroll();
				return;
			}
			if ( isMouseOnEdge( input ) ) resizing = true;
		}
		if ( resizing && leftBtn == KEYSTATE_ON ) {
			leftRatio = std::clamp( input.getNormalizedMousePos().x, 0.22f, 0.88f );
		}

		vec2 wheel = input.getMouseWheel();
		if ( overTabBar && ( wheel.y != 0.0f || wheel.x != 0.0f ) ) {
			float delta   = ( wheel.x != 0.0f ) ? wheel.x : wheel.y;
			tabScrollCols = std::clamp( tabScrollCols - int( std::round( delta * 6.0f ) ), 0, std::max( 0, maxTabScroll ) );
			return;
		}

		auto& curTab = tabs[ activeTab ];
		if ( ( wheel.y != 0.0f || wheel.x != 0.0f ) && isMouseInside( input ) ) {
			if ( input.shiftHeld() ) {
				float delta = ( wheel.x != 0.0f ) ? wheel.x : wheel.y;
				curTab.scrollX -= int( std::round( delta * 4.0f ) );
			} else {
				wheelAccumY -= wheel.y * 3.0f;
				int stepRows = int( wheelAccumY );
				if ( stepRows != 0 ) {
					wheelAccumY -= float( stepRows );
					curTab.scrollY += stepRows;
				}
			}
		}
		if ( input.getState4( KEY_TAB ) == KEYSTATE_RISING && tabs.size() > 1 ) {
			int step  = input.shiftHeld() ? -1 : 1;
			activeTab = ( activeTab + step + int( tabs.size() ) ) % int( tabs.size() );
		}
		if ( input.getState4( KEY_PAGEUP ) == KEYSTATE_RISING ) curTab.scrollY -= int( std::max( 1u, viewH - 2 ) );
		if ( input.getState4( KEY_PAGEDOWN ) == KEYSTATE_RISING ) curTab.scrollY += int( std::max( 1u, viewH - 2 ) );
		if ( input.getState4( KEY_HOME ) == KEYSTATE_RISING ) {
			curTab.scrollY = 0;
			curTab.scrollX = 0;
		}
		if ( input.getState4( KEY_END ) == KEYSTATE_RISING ) curTab.scrollY = int( curTab.lines.size() );
		clampActiveScroll();
	}

	void draw( textRenderer_t& text, walrusView_t& highlighter ) {
		auto* bgLayer = text.getLayer( "demoCodeBg" );
		auto* fgLayer = text.getLayer( "demoCodeFg" );
		if ( !bgLayer || !fgLayer ) return;
		bgLayer->clear();
		fgLayer->clear();
		tabHits.clear();
		boxCells = { 0, 0, 0, 0 };

		if ( tabs.empty() || fgLayer->cols < 64 || fgLayer->rows < 16 ) {
			bgLayer->visible = false;
			fgLayer->visible = false;
			return;
		}
		bgLayer->visible = true;
		fgLayer->visible = true;

		if ( !visible ) {
			std::string pill = " [C] Show Userspace Code ";
			uint32_t x1	 = fgLayer->cols - 2;
			uint32_t x0	 = ( x1 > pill.size() ) ? ( x1 - uint32_t( pill.size() ) ) : 1u;
			bgLayer->drawRectConstant( { x0, 1 }, { x1, 1 }, cChar_t( theme.bg, cp437::FILL_100 ) );
			fgLayer->writeString( { x0, 1 }, pill, theme.header );
			boxCells = { int( x0 ), 1, int( x1 ), 1 };
			return;
		}

		uint32_t x0 =
		    std::clamp( uint32_t( std::round( float( fgLayer->cols ) * leftRatio ) ), 12u, fgLayer->cols > 28u ? fgLayer->cols - 26u : 12u );
		uint32_t x1 = fgLayer->cols - 2;
		uint32_t y0 = 2;
		uint32_t y1 = fgLayer->rows - 3;
		if ( x1 <= x0 + 24 || y1 <= y0 + 10 ) return;
		boxCells	= { int( x0 ), int( y0 ), int( x1 ), int( y1 ) };
		uint32_t innerW = x1 - x0 - 1;

		bgLayer->drawRectConstant( { x0, y0 }, { x1, y1 }, cChar_t( theme.bg, cp437::FILL_100 ) );
		fgLayer->drawBox( { x0, y0 }, { x1, y1 }, theme.border, true );
		if ( edgeHovered ) {
			for ( uint32_t y = y0 + 1; y < y1; ++y )
				fgLayer->writeChar( { x0, y }, cp437::VERTICAL_DOUBLE, theme.header );
		}

		activeTab	       = std::clamp( activeTab, 0, int( tabs.size() ) - 1 );
		const auto& curTab     = tabs[ activeTab ];
		std::string headerText = fmt::format( " USERSPACE CODE // {} ", curTab.relPath );
		fgLayer->writeString( { x0 + 2, y0 }, headerText.substr( 0, innerW ), theme.header );

		// Render horizontally scrollable tab bar at y0 + 1
		uint32_t tabRowY = y0 + 1;
		int totalTabCols = 0;
		for ( size_t i = 0; i < tabs.size(); ++i ) {
			totalTabCols += int( tabs[ i ].fileName.size() ) + 3;
		}
		maxTabScroll  = std::max( 0, totalTabCols - int( innerW ) );
		tabScrollCols = std::clamp( tabScrollCols, 0, maxTabScroll );

		int cursorCol = 1 - tabScrollCols;
		for ( int i = 0; i < int( tabs.size() ); ++i ) {
			std::string chip = fmt::format( " {} ", tabs[ i ].fileName );
			int chipLen	 = int( chip.size() );
			int visStart	 = std::max( 1, cursorCol );
			int visEnd	 = std::min( int( innerW ), cursorCol + chipLen - 1 );
			if ( visEnd >= visStart ) {
				tabHits.push_back( { i, int( x0 ) + visStart, int( x0 ) + visEnd } );
				bool isActive = ( i == activeTab );
				bool isHov    = ( i == hoveredTab );
				glm::ivec3 bgCol =
				    isActive ? glm::ivec3{ 58, 42, 98 } : ( isHov ? glm::ivec3{ 38, 28, 66 } : glm::ivec3{ 24, 18, 42 } );
				glm::ivec3 txtCol = isActive ? glm::ivec3{ 248, 240, 255 } : ( isHov ? theme.header : theme.meta );
				bgLayer->drawRectConstant( { x0 + uint32_t( visStart ), tabRowY }, { x0 + uint32_t( visEnd ), tabRowY },
							   cChar_t( bgCol, cp437::FILL_100 ) );
				for ( int c = visStart; c <= visEnd; ++c ) {
					int chIdx = c - cursorCol;
					if ( chIdx >= 0 && chIdx < chipLen )
						fgLayer->writeChar( { x0 + uint32_t( c ), tabRowY }, uint8_t( chip[ chIdx ] ), txtCol );
				}
			}
			cursorCol += chipLen + 1;
		}
		if ( tabScrollCols > 0 ) fgLayer->writeChar( { x0 + 1, tabRowY }, '<', theme.preproc );
		if ( tabScrollCols < maxTabScroll ) fgLayer->writeChar( { x1 - 1, tabRowY }, '>', theme.preproc );

		// Separator below tab bar at y0 + 2
		uint32_t sepRowY = y0 + 2;
		fgLayer->writeChar( { x0, sepRowY }, 199, theme.border );
		fgLayer->writeChar( { x1, sepRowY }, 182, theme.border );
		for ( uint32_t x = x0 + 1; x < x1; ++x )
			fgLayer->writeChar( { x, sepRowY }, cp437::HORIZONTAL_SINGLE, theme.border );

		uint32_t codeY0	 = y0 + 3;
		uint32_t codeY1	 = y1 - 1;
		viewH		 = codeY1 - codeY0 + 1;
		int digits	 = std::max( 2, int( std::to_string( std::max< size_t >( 1, curTab.lines.size() ) ).size() ) );
		uint32_t gutterW = uint32_t( digits + 3 );
		viewW		 = ( innerW > gutterW ) ? ( innerW - gutterW ) : 1;
		clampActiveScroll();

		bool inBlock = false;
		for ( int pre = 0; pre < curTab.scrollY && pre < int( curTab.lines.size() ); ++pre ) {
			size_t pos = 0;
			while ( pos < curTab.lines[ pre ].size() ) {
				if ( !inBlock ) {
					size_t openPos = curTab.lines[ pre ].find( "/*", pos );
					if ( openPos == std::string::npos ) break;
					inBlock = true;
					pos	= openPos + 2;
				} else {
					size_t closePos = curTab.lines[ pre ].find( "*/", pos );
					if ( closePos == std::string::npos ) break;
					inBlock = false;
					pos	= closePos + 2;
				}
			}
		}

		for ( uint32_t row = 0; row < viewH; ++row ) {
			int idx = curTab.scrollY + int( row );
			if ( idx >= int( curTab.lines.size() ) ) break;
			uint32_t py	   = codeY0 + row;
			std::string numStr = fmt::format( "{:>{}} ", idx + 1, digits );
			fgLayer->writeString( { x0 + 1, py }, numStr, theme.lineNum );
			fgLayer->writeChar( { x0 + 1 + uint32_t( numStr.size() ), py }, cp437::VERTICAL_SINGLE, theme.lineNum );

			const std::string& rowLine = curTab.lines[ idx ];
			auto rowCols		   = highlighter.highlightLine( rowLine, inBlock );
			uint32_t codeX0		   = x0 + 1 + gutterW;
			for ( uint32_t col = 0; col < viewW; ++col ) {
				size_t srcIdx = size_t( curTab.scrollX ) + size_t( col );
				if ( srcIdx >= rowLine.size() ) break;
				fgLayer->writeCChar( { codeX0 + col, py }, cChar_t( rowCols[ srcIdx ], uint8_t( rowLine[ srcIdx ] ) ) );
			}
		}

		std::string footer = fmt::format( " File {}/{} | Ln {}/{} [Tab/Click:File] [C:Hide] ", activeTab + 1, tabs.size(),
						  curTab.lines.empty() ? 0 : ( curTab.scrollY + 1 ), curTab.lines.size() );
		if ( innerW > footer.size() + 2 ) fgLayer->writeString( { x1 - uint32_t( footer.size() ) - 1, y1 }, footer, theme.meta );
	}
};

#endif
