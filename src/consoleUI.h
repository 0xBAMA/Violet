#ifndef CONSOLEUI_H
#define CONSOLEUI_H

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fmt/format.h>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace cui {

constexpr std::string_view RESET = "\x1b[0m";
constexpr std::string_view VIOLET = "\x1b[38;5;141m";
constexpr std::string_view DIM_GRAY = "\x1b[38;5;240m";
constexpr std::string_view LIGHT = "\x1b[38;5;250m";
constexpr std::string_view GREEN = "\x1b[38;5;114m";
constexpr std::string_view YELLOW = "\x1b[38;5;221m";

constexpr std::string_view H_LINE = "\xE2\x94\x80";   // ─
constexpr std::string_view D_H_LINE = "\xE2\x95\x90"; // ═
constexpr std::string_view D_V_LINE = "\xE2\x95\x91"; // ║
constexpr std::string_view D_TL = "\xE2\x95\x94";     // ╔
constexpr std::string_view D_TR = "\xE2\x95\x97";     // ╗
constexpr std::string_view D_BL = "\xE2\x95\x9A";     // ╚
constexpr std::string_view D_BR = "\xE2\x95\x9D";     // ╝
constexpr std::string_view FULL_BLK = "\xE2\x96\x88"; // █
constexpr std::string_view SHADE_LT = "\xE2\x96\x91"; // ░

inline void initConsole() {
#ifdef _WIN32
	SetConsoleOutputCP( CP_UTF8 );
	HANDLE hOut = GetStdHandle( STD_OUTPUT_HANDLE );
	DWORD dwMode = 0;
	if ( hOut != INVALID_HANDLE_VALUE && GetConsoleMode( hOut, &dwMode ) ) SetConsoleMode( hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING );
#endif
}

inline uint32_t glyphCount( std::string_view s ) {
	uint32_t n = 0;
	for ( unsigned char c : s )
		if ( ( c & 0xC0 ) != 0x80 ) ++n;
	return ( n );
}

inline std::string repeatGlyph( std::string_view g, uint32_t n ) {
	std::string out;
	for ( uint32_t i = 0; i < n; ++i )
		out.append( g );
	return ( out );
}

inline std::string buildRule( uint32_t w = 64, std::string_view col = DIM_GRAY, uint32_t indent = 2 ) {
	return ( fmt::format( "{}{}{}{}", std::string( indent, ' ' ), col, repeatGlyph( H_LINE, w ), RESET ) );
}

inline std::string buildField( std::string_view k, std::string_view v, uint32_t kw = 13, uint32_t indent = 2 ) {
	return ( fmt::format( "{}{:<{}} : {}", std::string( indent, ' ' ), k, kw, v ) );
}

inline std::string buildVioletBanner( std::string_view sub = "Vulkan 1.3", uint32_t w = 62 ) {
	const std::string_view art[ 6 ] = { "  \xE2\x96\x88\xE2\x96\x88\xE2\x95\x97   \xE2\x96\x88\xE2\x96\x88\xE2\x95\x97\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97 "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97 \xE2\x96\x88\xE2\x96\x88\xE2\x95\x97     "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2"
					    "\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97",
					    "  \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91   "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x90\xE2\x95\x90\xE2"
					    "\x95\x90\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91     "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D\xE2\x95\x9A\xE2\x95\x90\xE2"
					    "\x95\x90\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D",
					    "  \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91   "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91   "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91     "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97     \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91",
					    "  \xE2\x95\x9A\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97 "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x9D\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91   "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91     "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D     \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91",
					    "   \xE2\x95\x9A\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x9D "
					    "\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x95\x9A\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2"
					    "\x95\x9D\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97\xE2\x96\x88\xE2\x96\x88\xE2\x96"
					    "\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97   \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91",
					    "    \xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D  \xE2\x95\x9A\xE2\x95\x90\xE2\x95\x9D "
					    "\xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D "
					    "\xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D\xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2"
					    "\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D   \xE2\x95\x9A\xE2\x95\x90\xE2\x95\x9D" };
	const std::string top = repeatGlyph( D_H_LINE, w );
	std::string out = fmt::format( "{}{}{}{}\n", VIOLET, D_TL, top, D_TR );
	for ( uint32_t i = 0; i < 6; ++i ) {
		const uint32_t cols = glyphCount( art[ i ] );
		if ( i == 5 && !sub.empty() ) {
			const uint32_t mid = ( w > cols + glyphCount( sub ) + 2 ) ? ( w - cols - glyphCount( sub ) - 2 ) : 1;
			out += fmt::format( "{}{}{}{}{}{}  {}{}\n", VIOLET, D_V_LINE, art[ i ], std::string( mid, ' ' ), LIGHT, sub, VIOLET, D_V_LINE );
		} else {
			out += fmt::format( "{}{}{}{}{}\n", VIOLET, D_V_LINE, art[ i ], std::string( w > cols ? w - cols : 0, ' ' ), D_V_LINE );
		}
	}
	return ( out + fmt::format( "{}{}{}{}{}\n", VIOLET, D_BL, top, D_BR, RESET ) );
}
struct profNode_t {
	std::string name;
	int parent = -1;
	int depth = 0;
	double ms = 0.0;
	bool finished = false;
	std::vector< int > children;
};

struct profiler_t {
	using clock_t = std::chrono::high_resolution_clock;
	std::vector< profNode_t > nodes;
	std::vector< int > activeStack;

	static profiler_t& instance() {
		static profiler_t inst;
		return ( inst );
	}

	void reset() {
		nodes.clear();
		activeStack.clear();
	}

	int begin( std::string_view name ) {
		int id = int( nodes.size() );
		int parent = activeStack.empty() ? -1 : activeStack.back();
		nodes.push_back( profNode_t{ std::string( name ), parent, int( activeStack.size() ), 0.0, false, {} } );
		if ( parent >= 0 ) nodes[ parent ].children.push_back( id );
		activeStack.push_back( id );
		return ( id );
	}

	void end( int id, double ms ) {
		if ( id >= 0 && id < int( nodes.size() ) ) {
			nodes[ id ].ms = ms;
			nodes[ id ].finished = true;
		}
		if ( !activeStack.empty() && activeStack.back() == id ) activeStack.pop_back();
	}

	void printNode( int id, double rootMs, const std::string& prefix, bool last ) const {
		const auto& n = nodes[ id ];
		const char* branch = ( n.depth == 0 ) ? "" : ( last ? "\xE2\x94\x94\xE2\x94\x80 " : "\xE2\x94\x9C\xE2\x94\x80 " );
		const double pct = ( rootMs > 0.0 ) ? ( n.ms / rootMs * 100.0 ) : 0.0;
		const auto col = ( n.ms >= 50.0 ) ? YELLOW : ( n.ms >= 10.0 ? LIGHT : GREEN );
		const std::string st = n.finished ? fmt::format( "{}{:7.2f} ms{} {:>5.1f}%", col, n.ms, RESET, pct ) : fmt::format( "{}[ACTIVE / CRASHED]{}", YELLOW, RESET );
		const uint32_t vis = glyphCount( prefix ) + ( n.depth == 0 ? 0u : 3u ) + glyphCount( n.name );
		const uint32_t pad = ( vis < 44 ) ? ( 44 - vis ) : 1;
		fmt::print( "  {}{}{}{}{}\n", prefix, branch, n.name, std::string( pad, ' ' ), st );
		std::string nextPfx = prefix + ( n.depth > 0 ? ( last ? "   " : "\xE2\x94\x82  " ) : "" );
		for ( size_t i = 0; i < n.children.size(); ++i )
			printNode( n.children[ i ], rootMs, nextPfx, ( i + 1 == n.children.size() ) );
	}

	void dumpTree( std::string_view title = "Startup Call Hierarchy" ) const {
		if ( nodes.empty() ) return;
		fmt::print( "{}\n  {}{}{}\n", buildRule( 64, DIM_GRAY, 2 ), VIOLET, title, RESET );
		for ( size_t i = 0; i < nodes.size(); ++i )
			if ( nodes[ i ].parent == -1 ) printNode( int( i ), nodes[ i ].ms, "", true );
		fmt::print( "{}\n", buildRule( 64, DIM_GRAY, 2 ) );
		fflush( stdout );
	}
};

struct profScope_t {
	int id;
	profiler_t::clock_t::time_point t0;
	explicit profScope_t( std::string_view name ) : id( profiler_t::instance().begin( name ) ), t0( profiler_t::clock_t::now() ) {}
	~profScope_t() { profiler_t::instance().end( id, std::chrono::duration< double, std::milli >( profiler_t::clock_t::now() - t0 ).count() ); }
};

} // namespace cui

#define VIOLET_CAT_I( a, b ) a##b
#define VIOLET_CAT( a, b ) VIOLET_CAT_I( a, b )
#define PROFILE_SCOPE( name ) cui::profScope_t VIOLET_CAT( _ps_, __LINE__ )( name )
#define PROFILE_FUNC() PROFILE_SCOPE( __func__ )

#endif
