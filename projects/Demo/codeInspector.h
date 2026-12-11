#ifndef CODEINSPECTOR_H
#define CODEINSPECTOR_H

#include "hyperbolicGraph.h"
#include "inputHandler.h"
#include "textRenderer.h"
#include <algorithm>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

struct codeSnippet_t {
	std::string title;
	std::vector< std::string > lines;
};

struct codeInspector_t {
	bool visible	  = false;
	bool resizing	  = false;
	bool edgeHovered  = false;
	float leftRatio	  = 0.58f;
	int activeDemo	  = -1;
	int scrollY	  = 0;
	int scrollX	  = 0;
	float wheelAccumY = 0.0f;
	uint32_t viewW	  = 48;
	uint32_t viewH	  = 24;
	glm::ivec4 boxCells{ 0, 0, 0, 0 }; // x0, y0, x1, y1 in character cells
	walrusTheme_t theme{};

	std::unordered_map< std::string, codeSnippet_t > snippets;

	static std::string expandTabs( const std::string& raw ) {
		std::string out;
		out.reserve( raw.size() + 8 );
		for ( unsigned char ch : raw ) {
			if ( ch == '\t' )
				out.append( "    " );
			else if ( ch >= 32 )
				out.push_back( char( ch ) );
		}
		return out;
	}

	void parseFile( const std::filesystem::path& filePath ) {
		std::ifstream in( filePath, std::ios::binary );
		if ( !in.is_open() ) return;

		std::unordered_map< std::string, std::vector< std::string > > activeTags;
		std::string line;
		int lineNum = 0;
		while ( std::getline( in, line ) ) {
			lineNum++;
			if ( !line.empty() && line.back() == '\r' ) line.pop_back();

			auto bPos = line.find( "@demo_begin(" );
			if ( bPos != std::string::npos ) {
				auto eParen = line.find( ')', bPos + 12 );
				if ( eParen != std::string::npos ) {
					std::string tag = line.substr( bPos + 12, eParen - ( bPos + 12 ) );
					auto& dst	= snippets[ tag ].lines;
					if ( !dst.empty() ) dst.push_back( "" );
					dst.push_back( fmt::format( "// --- {}:{} ---", filePath.filename().string(), lineNum + 1 ) );
					activeTags[ tag ] = {};
				}
				continue;
			}

			auto ePos = line.find( "@demo_end(" );
			if ( ePos != std::string::npos ) {
				auto eParen = line.find( ')', ePos + 10 );
				if ( eParen != std::string::npos ) {
					std::string tag = line.substr( ePos + 10, eParen - ( ePos + 10 ) );
					auto it		= activeTags.find( tag );
					if ( it != activeTags.end() ) {
						auto& block	 = it->second;
						size_t minIndent = std::string::npos;
						for ( const auto& bl : block ) {
							size_t firstNonWs = bl.find_first_not_of( " \t" );
							if ( firstNonWs != std::string::npos ) minIndent = std::min( minIndent, firstNonWs );
						}
						if ( minIndent == std::string::npos ) minIndent = 0;
						auto& dst = snippets[ tag ].lines;
						for ( const auto& bl : block ) {
							std::string trimmed = ( bl.size() >= minIndent ) ? bl.substr( minIndent ) : "";
							dst.push_back( expandTabs( trimmed ) );
						}
						activeTags.erase( it );
					}
				}
				continue;
			}

			for ( auto& [ tag, buf ] : activeTags )
				buf.push_back( line );
		}
	}

	void appendShaderFile( const std::string& tag, const std::filesystem::path& shaderPath ) {
		std::ifstream in( shaderPath, std::ios::binary );
		if ( !in.is_open() ) return;
		auto& dst = snippets[ tag ].lines;
		if ( !dst.empty() ) dst.push_back( "" );
		dst.push_back( fmt::format( "// === {} ===", shaderPath.filename().string() ) );
		std::string line;
		while ( std::getline( in, line ) ) {
			if ( !line.empty() && line.back() == '\r' ) line.pop_back();
			dst.push_back( expandTabs( line ) );
		}
	}

	void setDemo( int demoId, const std::string& tag, const std::string& title ) {
		if ( activeDemo != demoId ) {
			activeDemo = demoId;
			scrollY	   = 0;
			scrollX	   = 0;
		}
		if ( auto it = snippets.find( tag ); it != snippets.end() ) it->second.title = title;
	}

	void clampScroll( const std::vector< std::string >& lines ) {
		int maxY = std::max( 0, int( lines.size() ) - int( viewH ) );
		scrollY	 = std::clamp( scrollY, 0, maxY );
		int maxX = 0;
		for ( const auto& l : lines )
			maxX = std::max( maxX, int( l.size() ) - int( viewW ) );
		scrollX = std::clamp( scrollX, 0, std::max( 0, maxX ) );
	}

	bool isMouseOnEdge( const inputHandler_t& input ) const {
		if ( !visible || boxCells.z <= boxCells.x ) return false;
		ivec2 mp   = input.getMousePos();
		int edgePx = boxCells.x * 8 + 4;
		int cy	   = mp.y / 16;
		return ( std::abs( mp.x - edgePx ) <= 12 && cy >= boxCells.y && cy <= boxCells.w );
	}

	bool isMouseInside( const inputHandler_t& input ) const {
		if ( !visible || boxCells.z <= boxCells.x ) return false;
		ivec2 mp = input.getMousePos();
		int cx = mp.x / 8, cy = mp.y / 16;
		return ( cx >= boxCells.x && cx <= boxCells.z && cy >= boxCells.y && cy <= boxCells.w );
	}

	void update( const inputHandler_t& input, bool consoleOpen, bool expanded, const std::string& tag ) {
		if ( consoleOpen || !expanded ) {
			resizing    = false;
			edgeHovered = false;
			return;
		}
		if ( input.getState4( KEY_C ) == KEYSTATE_RISING && !input.ctrlHeld() ) {
			visible	 = !visible;
			resizing = false;
			return;
		}
		if ( !visible ) return;

		int lmb = input.getState4( MOUSE_BUTTON_LEFT );
		if ( lmb == KEYSTATE_FALLING || lmb == KEYSTATE_OFF ) resizing = false;
		edgeHovered = resizing || isMouseOnEdge( input );
		if ( lmb == KEYSTATE_RISING && isMouseOnEdge( input ) ) resizing = true;
		if ( resizing && lmb == KEYSTATE_ON ) {
			float nx  = input.getNormalizedMousePos().x;
			leftRatio = std::clamp( nx, 0.22f, 0.88f );
		}
		auto it = snippets.find( tag );
		if ( it == snippets.end() || it->second.lines.empty() ) return;
		const auto& lines = it->second.lines;

		vec2 wheel = input.getMouseWheel();
		if ( ( wheel.y != 0.0f || wheel.x != 0.0f ) && isMouseInside( input ) ) {
			if ( input.shiftHeld() ) {
				float d = ( wheel.x != 0.0f ) ? wheel.x : wheel.y;
				scrollX -= int( std::round( d * 4.0f ) );
			} else {
				wheelAccumY -= wheel.y * 3.0f;
				int steps = int( wheelAccumY );
				if ( steps != 0 ) {
					wheelAccumY -= float( steps );
					scrollY += steps;
				}
			}
		}
		if ( input.getState4( KEY_PAGEUP ) == KEYSTATE_RISING ) scrollY -= int( std::max( 1u, viewH - 2 ) );
		if ( input.getState4( KEY_PAGEDOWN ) == KEYSTATE_RISING ) scrollY += int( std::max( 1u, viewH - 2 ) );
		if ( input.getState4( KEY_HOME ) == KEYSTATE_RISING ) {
			scrollY = 0;
			scrollX = 0;
		}
		if ( input.getState4( KEY_END ) == KEYSTATE_RISING ) scrollY = int( lines.size() );
		clampScroll( lines );
	}

	void draw( textRenderer_t& text, walrusView_t& highlighter, bool expanded, const std::string& tag ) {
		auto* bg = text.getLayer( "demoCodeBg" );
		auto* fg = text.getLayer( "demoCodeFg" );
		if ( !bg || !fg ) return;
		bg->clear();
		fg->clear();
		boxCells = { 0, 0, 0, 0 };

		if ( !expanded || fg->cols < 64 || fg->rows < 14 ) {
			bg->visible = false;
			fg->visible = false;
			return;
		}
		bg->visible = true;
		fg->visible = true;

		if ( !visible ) {
			std::string pill = " [C] Show Userspace Code ";
			uint32_t x1	 = fg->cols - 2;
			uint32_t x0	 = ( x1 > pill.size() ) ? ( x1 - uint32_t( pill.size() ) ) : 1u;
			bg->drawRectConstant( { x0, 1 }, { x1, 1 }, cChar_t( theme.bg, cp437::FILL_100 ) );
			fg->writeString( { x0, 1 }, pill, theme.header );
			boxCells = { int( x0 ), 1, int( x1 ), 1 };
			return;
		}

		auto it = snippets.find( tag );
		if ( it == snippets.end() ) return;
		const auto& snip = it->second;

		uint32_t x0 = std::clamp( uint32_t( std::round( float( fg->cols ) * leftRatio ) ), 12u, fg->cols > 28u ? fg->cols - 26u : 12u );
		uint32_t x1 = fg->cols - 2;
		uint32_t y0 = 2;
		uint32_t y1 = fg->rows - 3;
		if ( x1 <= x0 + 24 || y1 <= y0 + 8 ) return;
		boxCells	= { int( x0 ), int( y0 ), int( x1 ), int( y1 ) };
		uint32_t innerW = x1 - x0 - 1;

		bg->drawRectConstant( { x0, y0 }, { x1, y1 }, cChar_t( theme.bg, cp437::FILL_100 ) );
		fg->drawBox( { x0, y0 }, { x1, y1 }, theme.border, true );
		if ( edgeHovered ) {
			for ( uint32_t y = y0 + 1; y < y1; ++y )
				fg->writeChar( { x0, y }, cp437::VERTICAL_DOUBLE, theme.header );
		}

		std::string hdr = fmt::format( " USERSPACE CODE // {} ", snip.title );
		fg->writeString( { x0 + 2, y0 }, hdr.substr( 0, innerW ), theme.header );

		uint32_t codeY0 = y0 + 1;
		uint32_t codeY1 = y1 - 1;
		viewH		= codeY1 - codeY0 + 1;

		int digits	 = std::max( 2, int( std::to_string( std::max< size_t >( 1, snip.lines.size() ) ).size() ) );
		uint32_t gutterW = uint32_t( digits + 3 );
		viewW		 = ( innerW > gutterW ) ? ( innerW - gutterW ) : 1;
		clampScroll( snip.lines );

		bool inBlock = false;
		for ( int pre = 0; pre < scrollY && pre < int( snip.lines.size() ); ++pre ) {
			size_t pos = 0;
			while ( pos < snip.lines[ pre ].size() ) {
				if ( !inBlock ) {
					size_t o = snip.lines[ pre ].find( "/*", pos );
					if ( o == std::string::npos ) break;
					inBlock = true;
					pos	= o + 2;
				} else {
					size_t c = snip.lines[ pre ].find( "*/", pos );
					if ( c == std::string::npos ) break;
					inBlock = false;
					pos	= c + 2;
				}
			}
		}

		for ( uint32_t row = 0; row < viewH; ++row ) {
			int idx = scrollY + int( row );
			if ( idx >= int( snip.lines.size() ) ) break;
			uint32_t py	   = codeY0 + row;
			std::string numStr = fmt::format( "{:>{}} ", idx + 1, digits );
			fg->writeString( { x0 + 1, py }, numStr, theme.lineNum );
			fg->writeChar( { x0 + 1 + uint32_t( numStr.size() ), py }, cp437::VERTICAL_SINGLE, theme.lineNum );

			const std::string& ln = snip.lines[ idx ];
			auto cols	      = highlighter.highlightLine( ln, inBlock );
			uint32_t codeX0	      = x0 + 1 + gutterW;
			for ( uint32_t c = 0; c < viewW; ++c ) {
				size_t srcIdx = size_t( scrollX ) + size_t( c );
				if ( srcIdx >= ln.size() ) break;
				fg->writeCChar( { codeX0 + c, py }, cChar_t( cols[ srcIdx ], uint8_t( ln[ srcIdx ] ) ) );
			}
		}

		std::string footer =
		    fmt::format( " Ln {}/{} [Wheel] [V:Bounds] [C:Hide] [Esc:Menu] ", snip.lines.empty() ? 0 : ( scrollY + 1 ), snip.lines.size() );
		if ( innerW > footer.size() + 2 ) fg->writeString( { x1 - uint32_t( footer.size() ) - 1, y1 }, footer, theme.meta );
	}
};

#endif
