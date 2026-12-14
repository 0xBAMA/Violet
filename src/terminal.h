#ifndef TERMINAL_H
#define TERMINAL_H

#include "autocomplete.h"
#include "consoleUI.h"
#include "inputHandler.h"
#include "projectRegistry.h"
#include "textRenderer.h"
#include "util/systemCompat.h"
#include "vk/vulkanContext.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <glm/glm.hpp>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

inline std::string fixedWidthTimeString() {
	auto now	= std::chrono::system_clock::now();
	std::time_t tt	= std::chrono::system_clock::to_time_t( now );
	std::tm localTm = agnosticLocaltime( tt );
	return ( fmt::format( "[{:02d}:{:02d}:{:02d}]", localTm.tm_hour, localTm.tm_min, localTm.tm_sec ) );
}

struct coloredStringBuilder_t {
	std::vector< cChar_t > data;
	static inline int selectedPalette		= 3; // default violet/rose palette
	static constexpr glm::ivec3 colorsets[ 4 ][ 5 ] = {
	    { { 17, 35, 24 }, { 72, 120, 40 }, { 137, 162, 87 }, { 191, 146, 23 }, { 166, 166, 166 } },
	    { { 58, 0, 0 }, { 124, 3, 0 }, { 224, 66, 23 }, { 242, 109, 31 }, { 166, 166, 166 } },
	    { { 7, 8, 16 }, { 82, 165, 222 }, { 172, 214, 246 }, { 235, 249, 255 }, { 166, 166, 166 } },
	    { { 19, 2, 8 }, { 70, 14, 43 }, { 213, 60, 106 }, { 255, 130, 116 }, { 210, 195, 235 } } };

	void reset() { data.clear(); }

	coloredStringBuilder_t& timestamp() {
		std::string ts = fixedWidthTimeString();
		for ( size_t i = 0; i < ts.size(); ++i ) {
			int idx = ( i == 0 || i == 3 || i == 6 || i == 9 ) ? 1 : 3;
			append( cChar_t( colorsets[ selectedPalette ][ idx ], uint8_t( ts[ i ] ) ) );
		}
		return ( *this );
	}

	coloredStringBuilder_t& append( cChar_t val ) {
		data.push_back( val );
		return ( *this );
	}

	coloredStringBuilder_t& append( const std::string& str, glm::ivec3 color ) {
		for ( unsigned char ch : str )
			append( cChar_t( color, ch ) );
		return ( *this );
	}

	coloredStringBuilder_t& append( const std::string& str, int colorIdx = 4 ) {
		return ( append( str, colorsets[ std::clamp( selectedPalette, 0, 3 ) ][ std::clamp( colorIdx, 0, 4 ) ] ) );
	}

	std::vector< cChar_t > flush() {
		std::vector< cChar_t > copy = std::move( data );
		reset();
		return ( copy );
	}
};

enum class cvarType_e { BOOL = 0, INT, IVEC2, IVEC3, IVEC4, FLOAT, VEC2, VEC3, VEC4, STRING, CVAR_NAME };

inline std::string getStringForType( cvarType_e t ) {
	static const char* names[] = { "bool", "int", "int2", "int3", "int4", "float", "vec2", "vec3", "vec4", "string", "cvar_name" };
	return ( names[ int( t ) ] );
}

struct var_t {
	std::string label;
	cvarType_e type = cvarType_e::BOOL;
	glm::vec4 data	= glm::vec4( 0.0f );
	std::string stringData;
	std::string description;

	var_t() = default;
	var_t( std::string l, cvarType_e t, std::string d ) : label( std::move( l ) ), type( t ), description( std::move( d ) ) {}

	std::string getStringRepresentation() const {
		switch ( type ) {
			case cvarType_e::BOOL:
				return ( data.x == 0.0f ? "false" : "true" );
			case cvarType_e::INT:
				return ( std::to_string( int( data.x ) ) );
			case cvarType_e::IVEC2:
				return ( fmt::format( "({} {})", int( data.x ), int( data.y ) ) );
			case cvarType_e::IVEC3:
				return ( fmt::format( "({} {} {})", int( data.x ), int( data.y ), int( data.z ) ) );
			case cvarType_e::IVEC4:
				return ( fmt::format( "({} {} {} {})", int( data.x ), int( data.y ), int( data.z ), int( data.w ) ) );
			case cvarType_e::FLOAT:
				return ( fmt::format( "{:.4f}", data.x ) );
			case cvarType_e::VEC2:
				return ( fmt::format( "({:.3f} {:.3f})", data.x, data.y ) );
			case cvarType_e::VEC3:
				return ( fmt::format( "({:.3f} {:.3f} {:.3f})", data.x, data.y, data.z ) );
			case cvarType_e::VEC4:
				return ( fmt::format( "({:.3f} {:.3f} {:.3f} {:.3f})", data.x, data.y, data.z, data.w ) );
			case cvarType_e::STRING:
				return ( stringData );
			default:
				return ( "" );
		}
	}
};

struct args_t {
	std::vector< var_t > args;
	var_t dummyVar;
	args_t() = default;
	args_t( std::vector< var_t > a ) : args( std::move( a ) ) {}
	var_t& operator[]( const std::string& label ) {
		for ( auto& a : args )
			if ( a.label == label ) return ( a );
		return ( dummyVar );
	}
	var_t& operator[]( size_t i ) { return ( args[ i ] ); }
	size_t count() const { return ( args.size() ); }
};

struct command_t {
	std::vector< std::string > labelAndAliases;
	args_t args;
	std::function< void( args_t ) > func;
	std::string description;

	bool commandStringMatch( const std::string& s ) const {
		for ( const auto& c : labelAndAliases )
			if ( c == s ) return ( true );
		return ( false );
	}

	std::string getAliasString() const {
		std::string v;
		for ( size_t i = 0; i < labelAndAliases.size(); ++i ) {
			v += labelAndAliases[ i ];
			if ( i + 1 < labelAndAliases.size() ) v += ", ";
		}
		return ( v );
	}

	void invoke( args_t a ) const { func( std::move( a ) ); }
};

struct cvarManager_t {
	var_t dummyVar;
	std::vector< var_t > vars;
	void add( var_t v ) { vars.push_back( std::move( v ) ); }
	var_t& operator[]( const std::string& label ) {
		for ( auto& v : vars )
			if ( v.label == label ) return ( v );
		return ( dummyVar );
	}
	var_t& operator[]( size_t i ) { return ( vars[ i ] ); }
	size_t count() const { return ( vars.size() ); }
	bool isValid( const std::string& label ) const {
		for ( const auto& v : vars )
			if ( v.label == label ) return ( true );
		return ( false );
	}
};
namespace cui {
struct toast_t {
	std::string tag, msg;
	glm::ivec3 col;
	uint64_t ms = 0;
};
struct logBus_t {
	std::mutex mtx;
	std::vector< toast_t > q;
	static logBus_t& get() {
		static logBus_t b;
		return b;
	}
	void push( std::string t, glm::ivec3 c, std::string m ) {
		std::lock_guard lk( mtx );
		q.push_back( { t, m, c, 0 } );
	}
};
template < typename... A > void logInfo( fmt::format_string< A... > f, A&&... a ) {
	logBus_t::get().push( "INFO", { 165, 135, 255 }, fmt::format( f, std::forward< A >( a )... ) );
}
template < typename... A > void logWarn( fmt::format_string< A... > f, A&&... a ) {
	logBus_t::get().push( "WARN", { 245, 200, 110 }, fmt::format( f, std::forward< A >( a )... ) );
}
template < typename... A > void logError( fmt::format_string< A... > f, A&&... a ) {
	logBus_t::get().push( "ERR ", { 255, 110, 145 }, fmt::format( f, std::forward< A >( a )... ) );
}
} // namespace cui
#define VIOLET_LOG( ... ) ::cui::logInfo( __VA_ARGS__ )
#define VIOLET_WARN( ... ) ::cui::logWarn( __VA_ARGS__ )
#define VIOLET_ERR( ... ) ::cui::logError( __VA_ARGS__ )

struct terminal_t {
	glm::uvec2 basePt	  = { 2, 2 };
	glm::uvec2 dims		  = { 120, 34 };
	bool active		  = false;
	uint64_t bootTicksMs	  = 0;
	float guakeSlide	  = 0.0f;
	uint64_t lastFrameTicksMs = 0;
	float lastConsolePixelH	  = 0.0f;
	std::vector< cui::toast_t > toasts;
	int cursorX	 = 0;
	int scrollOffset = 0;

	coloredStringBuilder_t csb;
	autocompleteTrie_t trie;
	autocompleteTrie_t trieCvar;
	std::vector< std::string > allStrings;
	std::vector< std::vector< cChar_t > > history;
	std::vector< std::vector< cChar_t > > systemFeed;
	static constexpr size_t MAX_SYSTEM_FEED = 80;

	std::string currentLine;
	int historyOffset = 0;
	std::string clicache;
	std::vector< std::string > userInputs;

	cvarManager_t cvars;
	std::unordered_map< std::string, std::function< void( const var_t& ) > > cvarCallbacks;
	std::vector< command_t > commands;
	bool bannerDirty	      = true;
	std::string activeProjectName = "Demo";
	sysMonitor_t sysMon;
	ivec2 lastMousePx = { -1, -1 };

	void addHistoryLine( std::vector< cChar_t > line ) { history.push_back( std::move( line ) ); }
	void addLineBreak() { addHistoryLine( csb.flush() ); }

	void logEvent( const std::string& category, const std::string& detail, int detailColor = 3 ) {
		auto line = csb.timestamp().append( " [", 4 ).append( category, 2 ).append( "] ", 4 ).append( detail, detailColor ).flush();
		systemFeed.push_back( line );
		if ( systemFeed.size() > MAX_SYSTEM_FEED ) systemFeed.erase( systemFeed.begin() );
		history.push_back( std::move( line ) );
	}

	void logScreenshot( const std::string& path, uint32_t w, uint32_t h ) { logEvent( "SHOT", fmt::format( "{}x{} -> {}", w, h, path ), 3 ); }

	void pushFeedLine( std::vector< cChar_t > line ) {
		systemFeed.push_back( line );
		if ( systemFeed.size() > MAX_SYSTEM_FEED ) systemFeed.erase( systemFeed.begin() );
		history.push_back( std::move( line ) );
	}

	void logDivider() {
		std::string rule( 76, char( cp437::HORIZONTAL_SINGLE ) );
		pushFeedLine( csb.append( "  " ).append( rule, glm::ivec3{ 72, 56, 108 } ).flush() );
	}

	void logHostInfo() {
		const char* plat = SDL_GetPlatform();
		const char* vdrv = SDL_GetCurrentVideoDriver();
		sysMon.update( 0, 0 );
		const int cores	  = int( sysMon.physicalCores );
		const int threads = int( sysMon.coreUsage.size() );
		const int ramMB	  = SDL_GetSystemRAM();
		const int cacheB  = SDL_GetCPUCacheLineSize();
		const char* simd =
		    SDL_HasAVX512F() ? "AVX-512" : ( SDL_HasAVX2() ? "AVX2" : ( SDL_HasNEON() ? "NEON" : ( SDL_HasSSE42() ? "SSE4.2" : "Scalar" ) ) );

		std::string dispStr = "Unknown";
		if ( const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode( SDL_GetPrimaryDisplay() ) ) {
			dispStr = fmt::format( "{}x{} @ {:.0f}Hz", dm->w, dm->h, dm->refresh_rate );
		}

		std::string dot = " ";
		dot += char( 7 );
		dot += " ";
		std::string hdr;
		hdr += char( 16 );
		hdr += " Host System   : ";
		pushFeedLine(
		    csb.append( "  " )
			.append( hdr, glm::ivec3{ 185, 135, 255 } )
			.append( plat ? plat : "Unknown", glm::ivec3{ 242, 232, 255 } )
			.append( dot, glm::ivec3{ 95, 78, 135 } )
			.append( fmt::format( "SDL {}.{}.{}", SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION ), glm::ivec3{ 175, 165, 200 } )
			.append( fmt::format( " ({})", vdrv ? vdrv : "headless" ), glm::ivec3{ 140, 130, 165 } )
			.flush() );

		pushFeedLine( csb.append( "    CPU / Memory  : ", glm::ivec3{ 155, 145, 180 } )
				  .append( fmt::format( "{} Physical Cores / {} Logical Threads", cores, threads ), glm::ivec3{ 125, 235, 170 } )
				  .append( dot, glm::ivec3{ 95, 78, 135 } )
				  .append( fmt::format( "{:.2f} GB RAM", double( ramMB ) / 1024.0 ), glm::ivec3{ 130, 225, 245 } )
				  .append( dot, glm::ivec3{ 95, 78, 135 } )
				  .append( fmt::format( "{}B Cache Line", cacheB ), glm::ivec3{ 200, 190, 220 } )
				  .append( dot, glm::ivec3{ 95, 78, 135 } )
				  .append( simd, glm::ivec3{ 215, 185, 255 } )
				  .flush() );

		pushFeedLine(
		    csb.append( "    Primary Disp  : ", glm::ivec3{ 155, 145, 180 } ).append( dispStr, glm::ivec3{ 235, 225, 255 } ).flush() );
		logDivider();
	}

	void logGpuReport( const gpuReport_t& rep ) {
		std::string hdr;
		hdr += char( 16 );
		hdr += " System GPUs   : ";
		pushFeedLine( csb.append( "  " )
				  .append( hdr, glm::ivec3{ 185, 135, 255 } )
				  .append( fmt::format( "{} device(s) detected", rep.gpus.size() ), glm::ivec3{ 225, 215, 245 } )
				  .flush() );
		logDivider();
		std::string dot = " ";
		dot += char( 7 );
		dot += " ";
		for ( const auto& g : rep.gpus ) {
			glm::ivec3 tagCol  = g.selected ? glm::ivec3{ 185, 135, 255 } : glm::ivec3{ 105, 95, 125 };
			glm::ivec3 nameCol = g.selected ? glm::ivec3{ 242, 232, 255 } : glm::ivec3{ 140, 130, 160 };
			glm::ivec3 subCol  = g.selected ? glm::ivec3{ 175, 165, 200 } : glm::ivec3{ 105, 95, 125 };
			std::string mark   = g.selected ? ( std::string( "  " ) + char( 4 ) + " " ) : "    ";
			pushFeedLine( csb.append( mark, glm::ivec3{ 125, 235, 170 } )
					  .append( fmt::format( "[ {} ] ", g.index ), tagCol )
					  .append( fmt::format( "{:<38}", g.name.substr( 0, 38 ) ), nameCol )
					  .append( fmt::format( "({:<10}", g.type ), subCol )
					  .append( " | ", glm::ivec3{ 80, 65, 110 } )
					  .append( fmt::format( "Drv {:>7})", g.driver ), subCol )
					  .flush() );
			pushFeedLine( csb.append( "        " )
					  .append( fmt::format( "API {}", g.api ), subCol )
					  .append( dot, glm::ivec3{ 95, 78, 135 } )
					  .append( fmt::format( "VRAM {:.2f} GB", g.vramGB ), g.selected ? glm::ivec3{ 130, 225, 245 } : subCol )
					  .append( dot, glm::ivec3{ 95, 78, 135 } )
					  .append( fmt::format( "Subgroup {}", g.subgroup ), subCol )
					  .append( dot, glm::ivec3{ 95, 78, 135 } )
					  .append( fmt::format( "Invoc {} | Shared {} KB", g.maxInvoc, g.sharedKB ), subCol )
					  .flush() );
			logDivider();
		}
		if ( !rep.activeDevice.empty() ) {
			pushFeedLine( csb.append( "  GPU Device    : ", glm::ivec3{ 155, 145, 180 } )
					  .append( rep.activeDevice, glm::ivec3{ 235, 225, 255 } )
					  .flush() );
			pushFeedLine( csb.append( "  Push / Work   : ", glm::ivec3{ 155, 145, 180 } )
					  .append( rep.pushWork, glm::ivec3{ 195, 185, 220 } )
					  .flush() );
			logDivider();
		}
	}

	void logProfilerNode( const cui::profiler_t& prof, int id, double rootMs, const std::string& pfx, bool last ) {
		const auto& n = prof.nodes[ id ];
		std::string br;
		if ( n.depth > 0 ) {
			br += char( last ? cp437::BOTTOM_LEFT_SINGLE : 195 );
			br += char( cp437::HORIZONTAL_SINGLE );
			br += ' ';
		}
		double pct = ( rootMs > 0.0 ) ? ( n.ms / rootMs * 100.0 ) : 0.0;
		glm::ivec3 col =
		    ( n.ms >= 50.0 ) ? glm::ivec3{ 255, 110, 145 } : ( n.ms >= 10.0 ? glm::ivec3{ 215, 185, 255 } : glm::ivec3{ 125, 235, 170 } );
		std::string st = n.finished ? fmt::format( "{:7.2f} ms {:>5.1f}%", n.ms, pct ) : " [ACTIVE]";
		uint32_t vis   = uint32_t( pfx.size() + br.size() + n.name.size() );
		uint32_t pad   = ( vis < 56u ) ? ( 56u - vis ) : 1u;
		addHistoryLine( csb.append( "  " )
				    .append( pfx, glm::ivec3{ 95, 80, 125 } )
				    .append( br, glm::ivec3{ 135, 105, 185 } )
				    .append( n.name, n.depth == 0 ? glm::ivec3{ 242, 232, 255 } : glm::ivec3{ 200, 190, 220 } )
				    .append( std::string( pad, ' ' ), 4 )
				    .append( st, col )
				    .flush() );
		std::string np =
		    pfx + ( n.depth > 0 ? ( last ? std::string( "   " ) : std::string( 1, char( cp437::VERTICAL_SINGLE ) ) + "  " ) : "" );
		for ( size_t i = 0; i < n.children.size(); ++i )
			logProfilerNode( prof, n.children[ i ], rootMs, np, ( i + 1 == n.children.size() ) );
	}

	void logProfilerTree( const cui::profiler_t& prof ) {
		if ( prof.nodes.empty() ) return;
		std::string hdr;
		hdr += char( 16 );
		hdr += " Startup Call Hierarchy";
		addHistoryLine( csb.append( "  " ).append( hdr, glm::ivec3{ 185, 135, 255 } ).flush() );
		for ( size_t i = 0; i < prof.nodes.size(); ++i )
			if ( prof.nodes[ i ].parent == -1 ) logProfilerNode( prof, int( i ), prof.nodes[ i ].ms, "", true );
		addHistoryLine( csb.append( "  " ).append( std::string( 76, char( cp437::HORIZONTAL_SINGLE ) ), glm::ivec3{ 72, 56, 108 } ).flush() );
	}

	void logStartupReport( const gpuReport_t& rep, const cui::profiler_t& prof ) {
		bootTicksMs = SDL_GetTicks();
		logHostInfo();
		logGpuReport( rep );
		logProfilerTree( prof );
	}

	void addCvar( const std::string& label, cvarType_e type, const std::string& description ) {
		if ( !cvars.isValid( label ) ) {
			cvars.add( var_t( label, type, description ) );
			trie.insert( label, 100 );
			trieCvar.insert( label, 100 );
			allStrings.push_back( label );
			std::sort( allStrings.begin(), allStrings.end() );
		}
	}

	void addCommand( std::vector< std::string > aliases, std::vector< var_t > argList, std::function< void( args_t ) > fn,
			 const std::string& description ) {
		command_t cmd{ std::move( aliases ), args_t( std::move( argList ) ), std::move( fn ), description };
		for ( const auto& alias : cmd.labelAndAliases ) {
			if ( std::find( allStrings.begin(), allStrings.end(), alias ) == allStrings.end() ) {
				trie.insert( alias, 100 );
				allStrings.push_back( alias );
				std::sort( allStrings.begin(), allStrings.end() );
			}
		}
		commands.push_back( std::move( cmd ) );
	}

	bool transparentBackground() { return ( cvars[ "terminalTransparent" ].data.x != 0.0f ); }

	struct keybindEntry_t {
		int key	   = 0;
		bool shift = false;
		std::string chord;
		std::string action;
		std::string description;
		std::function< void() > fn;
	};
	std::vector< keybindEntry_t > keybinds;

	void registerBind( int key, bool shift, std::string chord, std::string action, std::string desc, std::function< void() > fn ) {
		keybinds.push_back( { key, shift, std::move( chord ), std::move( action ), std::move( desc ), std::move( fn ) } );
	}

	void bindCvarInt( const std::string& name, int defVal, const std::string& desc, std::function< void( int ) > onChange = nullptr ) {
		if ( !cvars.isValid( name ) ) addCvar( name, cvarType_e::INT, desc );
		cvars[ name ].data.x = float( defVal );
		if ( onChange ) cvarCallbacks[ name ] = [ fn = std::move( onChange ) ]( const var_t& v ) { fn( int( v.data.x ) ); };
	}
	void notifyCvar( const std::string& name ) {
		auto it = cvarCallbacks.find( name );
		if ( it != cvarCallbacks.end() && cvars.isValid( name ) ) it->second( cvars[ name ] );
	}
	bool setCvarFromString( std::string name, std::string raw, bool fireCallback = true ) {
		if ( !name.empty() && name[ 0 ] == '$' ) name.erase( 0, 1 );
		if ( !cvars.isValid( name ) ) return false;
		auto& v = cvars[ name ];
		try {
			if ( v.type == cvarType_e::INT )
				v.data.x = float( std::stoi( raw ) );
			else if ( v.type == cvarType_e::FLOAT )
				v.data.x = std::stof( raw );
			else if ( v.type == cvarType_e::BOOL )
				v.data.x = ( raw == "1" || raw == "true" || raw == "yes" || raw == "on" ) ? 1.f : 0.f;
			else if ( v.type == cvarType_e::IVEC3 || v.type == cvarType_e::VEC3 ) {
				for ( char& ch : raw )
					if ( ch == '(' || ch == ')' || ch == ',' ) ch = ' ';
				std::stringstream ss( raw );
				float x = 0.0f, y = 0.0f, z = 0.0f;
				if ( !( ss >> x >> y >> z ) ) return false;
				v.data.x = x;
				v.data.y = y;
				v.data.z = z;
			} else
				v.stringData = raw;
		} catch ( ... ) {
			return false;
		}
		if ( fireCallback ) notifyCvar( name );
		return true;
	}
	bool loadYaml( const std::string& path ) {
		std::ifstream f( path );
		if ( !f.is_open() ) return false;
		std::string line, prefix;
		while ( std::getline( f, line ) ) {
			auto hash = line.find( '#' );
			if ( hash != std::string::npos ) line.erase( hash );
			size_t ind = line.find_first_not_of( " \t\r\n" );
			if ( ind == std::string::npos ) continue;
			size_t end    = line.find_last_not_of( " \t\r\n" );
			std::string s = line.substr( ind, end - ind + 1 );
			auto col      = s.find( ':' );
			if ( col == std::string::npos ) continue;
			std::string k	= s.substr( 0, col );
			std::string val = ( col + 1 < s.size() ) ? s.substr( col + 1 ) : "";
			size_t vi	= val.find_first_not_of( " \t" );
			val		= ( vi == std::string::npos ) ? "" : val.substr( vi );
			if ( val.size() >= 2 && ( val.front() == '"' || val.front() == '\'' ) ) val = val.substr( 1, val.size() - 2 );
			if ( ind == 0 && val.empty() ) {
				prefix = k;
				continue;
			}
			if ( ind == 0 ) prefix.clear();
			std::string full = prefix.empty() ? k : prefix + "_" + k;
			if ( setCvarFromString( full, val, true ) )
				addHistoryLine( csb.timestamp().append( " [YAML] ", 2 ).append( fmt::format( "{} = {}", full, val ), 3 ).flush() );
			else if ( setCvarFromString( k, val, true ) )
				addHistoryLine( csb.timestamp().append( " [YAML] ", 2 ).append( fmt::format( "{} = {}", k, val ), 3 ).flush() );
		}
		return true;
	}
	bool saveYaml( const std::string& path ) const {
		std::ofstream f( path );
		if ( !f.is_open() ) return false;
		f << "# Violet Engine startup configuration\n";
		for ( size_t i = 0; i < cvars.count(); ++i )
			f << cvars.vars[ i ].label << ": " << cvars.vars[ i ].getStringRepresentation() << "\n";
		return true;
	}

	static void runSourceDump( std::string_view activeProject = "Demo", bool dumpAllProjects = false ) {
		namespace fs	      = std::filesystem;
		const fs::path root   = PROJECT_ROOT_DIR;
		const fs::path capDir = root / "captures";
		fs::create_directories( capDir );

		auto now	    = std::chrono::system_clock::now();
		std::time_t tt	    = std::chrono::system_clock::to_time_t( now );
		std::tm ltm	    = agnosticLocaltime( tt );
		std::string outName = fmt::format( "sourcedump_{:04d}{:02d}{:02d}_{:02d}{:02d}{:02d}.txt", ltm.tm_year + 1900, ltm.tm_mon + 1,
						   ltm.tm_mday, ltm.tm_hour, ltm.tm_min, ltm.tm_sec );
		std::ofstream out( capDir / outName, std::ios::binary );
		if ( !out.is_open() ) {
			VIOLET_ERR( "sourcedump: failed to open {}", outName );
			return;
		}
		std::string activeDirName{ activeProject };
		bool activeIsDemo = false;
		for ( const auto& entry : projectRegistry_t::instance().entries ) {
			if ( entry.name == activeProject ) {
				activeIsDemo = ( entry.kind == projectKind_e::DEMO );
				if ( !entry.sourceFiles.empty() )
					activeDirName = fs::path( entry.sourceFiles[ 0 ] ).parent_path().filename().string();
				break;
			}
		}
		auto isTreeIgnored = []( const fs::path& p ) -> bool {
			std::string n = p.filename().string();
			return ( n == ".git" || n == "build" || n == "captures" || n == "third_party" || n == ".cache" );
		};
		auto isFileDirIgnored = [ & ]( const fs::path& p ) -> bool {
			if ( isTreeIgnored( p ) ) return ( true );
			std::string n = p.filename().string();
			if ( n == "thumbnails" ) return ( true );
			if ( !dumpAllProjects ) {
				if ( activeIsDemo ) {
					if ( p.parent_path() == ( root / "projects" ) && n != "Demos" ) return ( true );
				} else {
					if ( p.parent_path() == ( root / "projects" ) && n != activeDirName ) return ( true );
				}
			}
			return ( false );
		};
		auto isSourceExt = []( const fs::path& p ) -> bool {
			std::string e = p.extension().string();
			for ( auto& c : e )
				c = char( std::tolower( ( unsigned char )( c ) ) );
			std::string fn = p.filename().string();
			return ( fn == "CMakeLists.txt" || fn == "LICENSE" || fn == ".gitignore" || fn == ".gitattributes" || e == ".cpp" ||
				 e == ".c" || e == ".cc" || e == ".cxx" || e == ".h" || e == ".hpp" || e == ".inl" || e == ".glsl" || e == ".vert" ||
				 e == ".frag" || e == ".comp" || e == ".geom" || e == ".tesc" || e == ".tese" || e == ".hlsl" || e == ".cmake" ||
				 e == ".yaml" || e == ".yml" || e == ".json" || e == ".toml" || e == ".ini" || e == ".cfg" || e == ".md" ||
				 e == ".markdown" || e == ".txt" || e == ".rst" || e == ".xml" || e == ".py" || e == ".sh" || e == ".bat" ||
				 e == ".ps1" );
		};
		out << "Violet/\n";
		std::function< void( const fs::path&, const std::string& ) > writeTree;
		writeTree = [ & ]( const fs::path& dir, const std::string& pfx ) {
			std::vector< fs::directory_entry > entries;
			for ( const auto& e : fs::directory_iterator( dir ) )
				if ( !isTreeIgnored( e.path() ) ) entries.push_back( e );
			std::sort( entries.begin(), entries.end(),
				   []( const auto& a, const auto& b ) { return ( a.path().filename() < b.path().filename() ); } );
			for ( size_t i = 0; i < entries.size(); ++i ) {
				bool last	= ( i + 1 == entries.size() );
				const auto& ent = entries[ i ];
				out << pfx << ( last ? "`-- " : "|-- " ) << ent.path().filename().string() << ( ent.is_directory() ? "/\n" : "\n" );
				if ( ent.is_directory() ) {
					writeTree( ent.path(), pfx + ( last ? "    " : "|   " ) );
				}
			}
		};
		writeTree( root, "" );
		std::vector< fs::path > files;
		for ( auto it = fs::recursive_directory_iterator( root ); it != fs::recursive_directory_iterator(); ++it ) {
			if ( fs::is_directory( it->path() ) ) {
				if ( isFileDirIgnored( it->path() ) ) it.disable_recursion_pending();
				continue;
			}
			if ( fs::is_regular_file( it->path() ) && isSourceExt( it->path() ) && it->path().filename() != "leaderboard.yaml" )
				files.push_back( it->path() );
		}
		std::sort( files.begin(), files.end() );
		std::string sep( 80, '=' );
		size_t totalLines = 0;
		for ( const auto& f : files ) {
			std::ifstream in( f, std::ios::binary );
			if ( !in.is_open() ) continue;
			std::string content( ( std::istreambuf_iterator< char >( in ) ), std::istreambuf_iterator< char >() );
			size_t lines = content.empty() ? 0 : std::count( content.begin(), content.end(), '\n' ) + 1;
			totalLines += lines;
			std::string rel = fs::relative( f, root ).generic_string();
			out << "\n" << sep << "\n";
			out << "FILE: Violet/" << rel << " | LINES: " << lines << "\n";
			out << sep << "\n";
			out << content;
			if ( !content.empty() && content.back() != '\n' ) out << '\n';
		}
		VIOLET_LOG( "sourcedump [{}]: wrote {} files ({} lines) -> captures/{}", dumpAllProjects ? "all" : activeProject, files.size(),
			    totalLines, outName );
	}
	void addTerminalLocalCommands() {
		addCommand(
		    { "sourcedump" }, {}, [ this ]( args_t ) { runSourceDump( activeProjectName, false ); },
		    "Serialize engine, Demo, and active project sources." );
		addCommand(
		    { "sourcedump" }, { { "scope", cvarType_e::STRING, "Pass 'all' to include all project directories." } },
		    [ this ]( args_t args ) {
			    if ( args[ "scope" ].stringData == "all" )
				    runSourceDump( activeProjectName, true );
			    else
				    VIOLET_ERR( "Usage: sourcedump [all]" );
		    },
		    "Serialize engine and all project sources." );
		addCommand(
		    { "newProject" }, { { "name", cvarType_e::STRING, "Project name." } },
		    [ this ]( args_t args ) {
			    std::string n = args[ "name" ].stringData;
			    for ( unsigned char c : n )
				    if ( !std::isalnum( c ) && c != '_' ) {
					    VIOLET_ERR( "Invalid name" );
					    return;
				    }
			    std::string cmd =
				fmt::format( "powershell -ExecutionPolicy Bypass -File \"{}/scripts/new_project.ps1\" \"{}\"", PROJECT_ROOT_DIR, n );
			    if ( std::system( cmd.c_str() ) == 0 )
				    VIOLET_LOG( "Created projects/{}", n );
			    else
				    VIOLET_ERR( "newProject failed" );
		    },
		    "Create a new project via scripts/new_project." );

		addCommand(
		    { "colorPreset" }, { { "select", cvarType_e::INT, "Palette index (0-3)." } },
		    [ this ]( args_t args ) { csb.selectedPalette = std::clamp( int( args[ "select" ].data.x ), 0, 3 ); },
		    "Select terminal color palette (0-3)." );

		addCommand(
		    { "echo", "e" }, { { "string", cvarType_e::STRING, "Message to echo." } },
		    [ this ]( args_t args ) { addHistoryLine( csb.append( args[ "string" ].stringData, 4 ).flush() ); },
		    "Echo a string to terminal history." );

		addCommand(
		    { "simCpu" },
		    { { "cores", cvarType_e::INT, "Simulated physical cores (0 = real hardware)." },
		      { "threads", cvarType_e::INT, "Simulated logical threads." } },
		    [ this ]( args_t args ) {
			    int c		 = std::max( 0, int( args[ "cores" ].data.x ) );
			    int t		 = std::max( 0, int( args[ "threads" ].data.x ) );
			    sysMon.simCores	 = uint32_t( c );
			    sysMon.simThreads	 = uint32_t( t );
			    sysMon.physicalCores = 0;
			    sysMon.cpuBrand.clear();
			    sysMon.initialized = false;
			    if ( c == 0 )
				    VIOLET_LOG( "Restored real CPU telemetry" );
			    else
				    VIOLET_LOG( "Simulating {}C / {}T CPU topology", c, std::max( c, t ) );
		    },
		    "Simulate a custom core/thread topology (e.g. simCpu 36 72, or simCpu 0 0 to reset)." );

		addCommand(
		    { "clear" }, {},
		    [ this ]( args_t ) {
			    history.clear();
			    systemFeed.clear();
		    },
		    "Clear terminal history and event feed." );

		addCommand(
		    { "list", "ls", "help" }, {},
		    [ this ]( args_t ) {
			    addLineBreak();
			    for ( const auto& cmd : commands ) {
				    addHistoryLine(
					csb.append( "  > " ).append( cmd.getAliasString(), 2 ).append( " : " ).append( cmd.description, 4 ).flush() );
				    for ( const auto& v : cmd.args.args )
					    addHistoryLine( csb.append( "      " + v.label + " (", 2 )
								.append( getStringForType( v.type ), 3 )
								.append( "): " + v.description, 4 )
								.flush() );
			    }
			    addLineBreak();
		    },
		    "List all active commands and their arguments." );

		addCvar( "terminalTransparent", cvarType_e::BOOL, "Use translucent background overlay when terminal is open." );
		cvars[ "terminalTransparent" ].data.x = 1.0f;

		addCommand(
		    { "binds", "keys" }, {},
		    [ this ]( args_t ) {
			    addLineBreak();
			    addHistoryLine( csb.append( "  KEY            ACTION            DESCRIPTION", 2 ).flush() );
			    addHistoryLine( csb.append( "  ----------------------------------------------------------", 4 ).flush() );
			    for ( const auto& b : keybinds ) {
				    addHistoryLine( csb.append( fmt::format( "  {:<14} ", b.chord ), 3 )
							.append( fmt::format( "{:<17} ", b.action ), 2 )
							.append( b.description, 1 )
							.flush() );
			    }
			    addLineBreak();
		    },
		    "Dump all currently bound keys and actions." );
		addCommand(
		    { "cvars" }, {},
		    [ this ]( args_t ) {
			    addLineBreak();
			    for ( size_t i = 0; i < cvars.count(); ++i ) {
				    addHistoryLine( csb.append( "  $" + cvars.vars[ i ].label + " (", 2 )
							.append( getStringForType( cvars[ i ].type ), 3 )
							.append( ") = ", 4 )
							.append( cvars.vars[ i ].getStringRepresentation(), 3 )
							.flush() );
			    }
			    addLineBreak();
		    },
		    "List all active cvars and their values." );
		addCommand(
		    { "saveConfig" }, {},
		    [ this ]( args_t ) {
			    const std::string p = PROJECT_ROOT_DIR "/violet.yaml";
			    if ( saveYaml( p ) )
				    VIOLET_LOG( "Saved violet.yaml" );
			    else
				    VIOLET_ERR( "Failed to write violet.yaml" );
		    },
		    "Save all cvars to violet.yaml." );
		addCommand(
		    { "loadConfig" }, {},
		    [ this ]( args_t ) {
			    const std::string p = PROJECT_ROOT_DIR "/violet.yaml";
			    if ( loadYaml( p ) )
				    VIOLET_LOG( "Loaded violet.yaml" );
			    else
				    VIOLET_WARN( "violet.yaml not found" );
		    },
		    "Reload cvars from violet.yaml." );

		auto assignLambda = [ this ]( args_t args ) {
			std::string name = args[ "cvar" ].stringData;
			if ( !name.empty() && name[ 0 ] == '$' ) name.erase( 0, 1 );
			if ( cvars.isValid( name ) ) {
				if ( args[ "value" ].type == cvars[ name ].type ) {
					cvars[ name ].data	 = args[ "value" ].data;
					cvars[ name ].stringData = args[ "value" ].stringData;
					notifyCvar( name );

					logEvent( "CVAR", fmt::format( "${} = {}", name, cvars[ name ].getStringRepresentation() ), 3 );
				} else {
					addHistoryLine( csb.append( "  Error: assignment type mismatch", 2 ).flush() );
				}
			} else {
				addHistoryLine( csb.append( "  Error: cvar \"" + name + "\" not found", 2 ).flush() );
			}
		};

		for ( cvarType_e t : { cvarType_e::BOOL, cvarType_e::INT, cvarType_e::IVEC2, cvarType_e::IVEC3, cvarType_e::IVEC4, cvarType_e::FLOAT,
				       cvarType_e::VEC2, cvarType_e::VEC3, cvarType_e::VEC4, cvarType_e::STRING } ) {
			addCommand( { "assign" }, { var_t( "cvar", cvarType_e::CVAR_NAME, "Target cvar." ), var_t( "value", t, "Value." ) },
				    assignLambda, "Assign a value to a cvar." );
		}
	}
	static bool isIntStr( const std::string& s ) {
		if ( s.empty() ) return ( false );
		size_t i = ( s[ 0 ] == '-' ) ? 1 : 0;
		if ( i == s.size() ) return ( false );
		for ( ; i < s.size(); ++i )
			if ( !std::isdigit( static_cast< unsigned char >( s[ i ] ) ) ) return ( false );
		return ( true );
	}

	static bool isFloatStr( const std::string& s ) {
		if ( s.empty() ) return ( false );
		size_t i = ( s[ 0 ] == '-' ) ? 1 : 0;
		bool dot = false, dig = false;
		for ( ; i < s.size(); ++i ) {
			if ( std::isdigit( static_cast< unsigned char >( s[ i ] ) ) )
				dig = true;
			else if ( s[ i ] == '.' && !dot )
				dot = true;
			else
				return ( false );
		}
		return ( dig );
	}

	bool parseForCommand( size_t cmdIdx, const std::string& argStr ) {
		std::stringstream ss( argStr );
		for ( size_t i = 0; i < commands[ cmdIdx ].args.count(); ++i ) {
			var_t& arg = commands[ cmdIdx ].args[ i ];
			std::string tok;
			if ( arg.type == cvarType_e::CVAR_NAME ) {
				if ( !( ss >> tok ) ) return ( false );
				arg.stringData = tok;
				continue;
			}
			if ( ss.peek() == '$' ) {
				ss >> tok;
				tok.erase( 0, 1 );
				if ( !cvars.isValid( tok ) || cvars[ tok ].type != arg.type ) return ( false );
				arg.data       = cvars[ tok ].data;
				arg.stringData = cvars[ tok ].stringData;
				continue;
			}
			int n = 1;
			switch ( arg.type ) {
				case cvarType_e::BOOL: {
					bool b = false;
					if ( !( ss >> std::boolalpha >> b ) ) return ( false );
					arg.data[ 0 ] = b ? 1.0f : 0.0f;
					break;
				}
				case cvarType_e::IVEC4:
					n = 4;
					goto parse_ints;
				case cvarType_e::IVEC3:
					n = 3;
					goto parse_ints;
				case cvarType_e::IVEC2:
					n = 2;
					goto parse_ints;
				case cvarType_e::INT:
				parse_ints:
					for ( int j = 0; j < n; ++j ) {
						if ( !( ss >> tok ) || !isIntStr( tok ) ) return ( false );
						arg.data[ j ] = float( std::stoi( tok ) );
					}
					break;
				case cvarType_e::VEC4:
					n = 4;
					goto parse_floats;
				case cvarType_e::VEC3:
					n = 3;
					goto parse_floats;
				case cvarType_e::VEC2:
					n = 2;
					goto parse_floats;
				case cvarType_e::FLOAT:
				parse_floats:
					for ( int j = 0; j < n; ++j ) {
						if ( !( ss >> tok ) || isIntStr( tok ) || !isFloatStr( tok ) ) return ( false );
						arg.data[ j ] = std::stof( tok );
					}
					break;
				case cvarType_e::STRING:
					if ( !( ss >> tok ) || isFloatStr( tok ) || tok == "true" || tok == "false" ) return ( false );
					arg.stringData = tok;
					break;
				default:
					return ( false );
			}
		}
		std::string extra;
		return ( !( ss >> extra ) );
	}

	terminal_t() {
		trie.insert( "true", 100 );
		trie.insert( "false", 100 );
		trieCvar.insert( "true", 100 );
		trieCvar.insert( "false", 100 );
		addTerminalLocalCommands();
	}

	void update( const inputHandler_t& in ) {
		if ( in.getState4( KEY_F10 ) == KEYSTATE_RISING || in.getState4( KEY_F12 ) == KEYSTATE_RISING ) {
			active	    = !active;
			bannerDirty = true;
			bootTicksMs = 1;
		}
		lastMousePx = in.getMousePos();
		if ( !active ) return;

		const bool ctrl	 = in.ctrlHeld();
		const bool shift = in.shiftHeld();

		if ( in.getState4( KEY_UP ) == KEYSTATE_RISING && !userInputs.empty() ) {
			if ( historyOffset == 0 ) clicache = currentLine;
			historyOffset = std::clamp( historyOffset + 1, 0, int( userInputs.size() ) );
			currentLine   = userInputs[ userInputs.size() - historyOffset ];
			cursorX	      = int( currentLine.size() );
		}
		if ( in.getState4( KEY_DOWN ) == KEYSTATE_RISING && !userInputs.empty() && historyOffset > 0 ) {
			historyOffset--;
			currentLine = ( historyOffset == 0 ) ? clicache : userInputs[ userInputs.size() - historyOffset ];
			cursorX	    = int( currentLine.size() );
		}
		if ( in.getState4( KEY_PAGEUP ) == KEYSTATE_RISING ) scrollOffset += shift ? 10 : 1;
		if ( in.getState4( KEY_PAGEDOWN ) == KEYSTATE_RISING ) scrollOffset = std::max( 0, scrollOffset - ( shift ? 10 : 1 ) );
		if ( in.getState4( KEY_TAB ) == KEYSTATE_RISING ) tab();
		if ( in.getState4( KEY_LEFT ) == KEYSTATE_RISING ) cursorX = std::max( 0, cursorX - ( ctrl ? 4 : 1 ) );
		if ( in.getState4( KEY_RIGHT ) == KEYSTATE_RISING ) cursorX = std::min( int( currentLine.size() ), cursorX + ( ctrl ? 4 : 1 ) );
		if ( in.getState4( KEY_HOME ) == KEYSTATE_RISING ) cursorX = 0;
		if ( in.getState4( KEY_END ) == KEYSTATE_RISING ) cursorX = int( currentLine.size() );
		if ( in.getState4( KEY_BACKSPACE ) == KEYSTATE_RISING && cursorX > 0 && !currentLine.empty() ) {
			historyOffset = 0;
			currentLine.erase( currentLine.begin() + ( cursorX - 1 ) );
			cursorX--;
		}
		if ( in.getState4( KEY_DELETE ) == KEYSTATE_RISING && cursorX < int( currentLine.size() ) ) {
			historyOffset = 0;
			currentLine.erase( currentLine.begin() + cursorX );
		}
		if ( in.getState4( KEY_ENTER ) == KEYSTATE_RISING ) enter();
		if ( in.getState4( KEY_SPACE ) == KEYSTATE_RISING ) addChar( ' ' );

		const char* letters = " abcdefghijklmnopqrstuvwxyz";
		for ( int i = 1; i <= 26; ++i )
			if ( in.getState4( keyName_t( i ) ) == KEYSTATE_RISING )
				addChar( shift ? char( std::toupper( letters[ i ] ) ) : letters[ i ] );

		const char* nums   = "0123456789";
		const char* shifts = ")!@#$%^&*(";
		for ( int i = 27; i < 37; ++i )
			if ( in.getState4( keyName_t( i ) ) == KEYSTATE_RISING ) addChar( shift ? shifts[ i - 27 ] : nums[ i - 27 ] );

		struct punct_t {
			keyName_t k;
			char n, s;
		};
		// clang-format off
		static constexpr punct_t puncts[] = { { KEY_PERIOD, '.', '>' },	       { KEY_COMMA, ',', '<' },	      { KEY_SLASH, '/', '?' },
						      { KEY_SEMICOLON, ';', ':' },     { KEY_BACKSLASH, '\\', '|' },  { KEY_LEFT_BRACKET, '[', '{' },
						      { KEY_RIGHT_BRACKET, ']', '}' }, { KEY_APOSTROPHE, '\'', '"' }, { KEY_GRAVE, '`', '~' },
						      { KEY_MINUS, '-', '_' },	       { KEY_EQUALS, '=', '+' } };
		// clang-format on
		for ( const auto& p : puncts )
			if ( in.getState4( p.k ) == KEYSTATE_RISING ) addChar( shift ? p.s : p.n );
	}

	void addChar( char c ) {
		historyOffset = 0;
		currentLine.insert( currentLine.begin() + cursorX, c );
		cursorX++;
	}
	void tab() {
		std::string tok = currentLine;
		while ( !tok.empty() && std::isspace( static_cast< unsigned char >( tok.back() ) ) )
			tok.pop_back();
		size_t sp	 = tok.find_last_of( " \t" );
		bool hasSp	 = ( sp != std::string::npos );
		std::string last = hasSp ? tok.substr( sp + 1 ) : tok;
		if ( !last.empty() && last[ 0 ] == '$' ) {
			auto out = trieCvar.predictCompletions( last.substr( 1 ), 10 );
			if ( out.size() == 1 ) {
				currentLine.erase( currentLine.end() - last.size(), currentLine.end() );
				currentLine += "$" + out[ 0 ];
				cursorX = int( currentLine.size() );
			} else if ( !out.empty() ) {
				for ( const auto& s : out )
					csb.append( "$", 2 ).append( s + " ", 4 );
				addHistoryLine( csb.flush() );
			}
		} else if ( !last.empty() ) {
			auto out = trie.predictCompletions( last, 10 );
			if ( out.size() == 1 ) {
				currentLine.erase( currentLine.end() - last.size(), currentLine.end() );
				currentLine += out[ 0 ];
				cursorX = int( currentLine.size() );
			} else if ( !out.empty() ) {
				std::string line;
				for ( const auto& s : out )
					line += s + " ";
				addHistoryLine( csb.append( line, 2 ).flush() );
			}
		} else {
			std::string line;
			for ( size_t i = 0; i < std::min< size_t >( 10, allStrings.size() ); ++i )
				line += allStrings[ i ] + " ";
			if ( allStrings.size() > 10 ) line += "...";
			addHistoryLine( csb.append( line, 2 ).flush() );
		}
	}

	void enter() {
		addHistoryLine( csb.timestamp().append( " " ).append( currentLine, 4 ).flush() );
		std::string inputStr = currentLine;
		currentLine.clear();
		cursorX	      = 0;
		scrollOffset  = 0;
		historyOffset = 0;
		if ( inputStr.empty() ) return;

		userInputs.push_back( inputStr );
		// Direct CVar get/set: "r_width", "r_width 500", "$r_width = 500"
		{
			std::string s = inputStr;
			if ( !s.empty() && s[ 0 ] == '$' ) s.erase( 0, 1 );
			size_t sep    = s.find_first_of( " =" );
			std::string k = ( sep == std::string::npos ) ? s : s.substr( 0, sep );
			if ( cvars.isValid( k ) ) {
				if ( sep == std::string::npos ) {
					addHistoryLine( csb.append( "  $" + k + " (", 2 )
							    .append( getStringForType( cvars[ k ].type ), 3 )
							    .append( ") = ", 4 )
							    .append( cvars[ k ].getStringRepresentation(), 3 )
							    .append( "  // " + cvars[ k ].description, 1 )
							    .flush() );
					return;
				}
				size_t vi	= s.find_first_not_of( " =", sep );
				std::string val = ( vi == std::string::npos ) ? "" : s.substr( vi );
				if ( setCvarFromString( k, val, true ) ) {
					logEvent( "CVAR", fmt::format( "${} = {}", k, cvars[ k ].getStringRepresentation() ), 3 );
				} else {
					addHistoryLine( csb.append( "  Error: invalid value for $" + k, 4 ).flush() );
				}
				return;
			}
		}
		size_t sp	= inputStr.find( ' ' );
		std::string cmd = inputStr.substr( 0, sp );
		std::string arg = ( sp == std::string::npos ) ? "" : inputStr.substr( sp + 1 );

		bool found = false, invoked = false;
		for ( size_t i = 0; i < commands.size(); ++i ) {
			if ( commands[ i ].commandStringMatch( cmd ) ) {
				found = true;
				if ( parseForCommand( i, arg ) ) {
					commands[ i ].invoke( commands[ i ].args );
					invoked = true;
					break;
				}
			}
		}
		if ( found && !invoked )
			addHistoryLine( csb.append( "  Error: invalid arguments for \"" + cmd + "\" (type 'list' for usage)", 2 ).flush() );
		else if ( !found )
			addHistoryLine( csb.append( "  Error: command \"" + cmd + "\" not found", 2 ).flush() );
	}

	static const std::array< std::string, 8 >& violetBannerArt() {
		static const std::array< std::string, 8 > art = []() {
			const char F = char( 219 ), D = char( 178 ), M = char( 177 ), L = char( 176 );
			const char B = char( 220 ), T = char( 223 );
			// Sleek tall gothic V (10 cols) + tucked IOLET (ends at col 52)
			return std::array< std::string, 8 >{
			    fmt::format( "  {5}{0}{0}{1}   {1}{0}{0}{5}  {1}{0}{1}  {3}{1}{0}{0}{0}{1}{3}  {1}{0}{1}     {1}{0}{0}{0}{0}{1}  "
					 "{1}{0}{0}{0}{0}{0}{1}",
					 F, D, M, L, B, T ),
			    fmt::format(
				"   {1}{0}{1}   {1}{0}{1}   {2}{0}{2}  {2}{0}{2} {2}{0}{2}  {2}{0}{2}     {2}{0}{2}{5}{5}{5}  {5}{5}{2}{0}{2}{5}{5}",
				F, D, M, L, B, T ),
			    fmt::format( "   {3}{0}{0}{1} {1}{0}{0}{3}   {1}{0}{1}  {1}{0}{1} {1}{0}{1}  {1}{0}{1}     {1}{0}{0}{0}{1}     {1}{0}{1}",
					 F, D, M, L, B, T ),
			    fmt::format( "    {1}{0}{1} {1}{0}{1}    {2}{0}{2}  {2}{0}{2} {2}{0}{2}  {2}{0}{2}     {2}{0}{2}{4}{4}{4}    {2}{0}{2}",
					 F, D, M, L, B, T ),
			    fmt::format(
				"    {3}{0}{0}{0}{0}{0}{3}    {1}{0}{1}  {3}{1}{0}{0}{0}{1}{3}  {1}{0}{0}{0}{0}{1}  {1}{0}{0}{0}{0}{1}    {1}{0}{1}",
				F, D, M, L, B, T ),
			    fmt::format( "     {1}{0}{0}{0}{1}     {5}{5}{5}    {5}{5}{5}    {5}{5}{5}{5}{5}{5}  {5}{5}{5}{5}{5}{5}    {5}{5}{5}", F,
					 D, M, L, B, T ),
			    fmt::format( "     {3}{0}{0}{0}{3}", F, D, M, L, B, T ),
			    fmt::format( "      {5}{0}{5}", F, D, M, L, B, T ) };
		}();
		return ( art );
	}

	void drawHeaderBox( textLayer_t& fg, textLayer_t& hi, uint32_t bx, uint32_t by, uint32_t boxW ) const {
		fg.drawBox( { bx, by }, { bx + boxW - 1, by + 9 }, { 155, 105, 245 }, true );
		static constexpr glm::ivec3 grad[ 8 ] = { { 250, 240, 255 }, { 236, 215, 255 }, { 220, 188, 255 }, { 202, 160, 252 },
							  { 184, 134, 248 }, { 166, 110, 240 }, { 150, 92, 232 },  { 136, 78, 222 } };
		const auto& art			      = violetBannerArt();
		for ( uint32_t r = 0; r < 8; ++r )
			for ( uint32_t c = 0; c < uint32_t( art[ r ].size() ) && ( bx + 1 + c ) < ( bx + boxW - 1 ); ++c )
				if ( uint8_t ch = uint8_t( art[ r ][ c ] ); ch != ' ' )
					fg.writeCChar( { bx + 1 + c, by + 1 + r }, cChar_t( grad[ r ], ch ) );
		// Rule & V U L K A N  1 . 3 tucked directly beneath IOLET (cols 15..51)
		const uint32_t ruleStart = bx + 15;
		const uint32_t ruleEnd	 = std::min< uint32_t >( bx + 52, bx + boxW - 2 );
		for ( uint32_t x = ruleStart; x < ruleEnd; ++x )
			fg.writeChar( { x, by + 7 }, cp437::HORIZONTAL_SINGLE, { 95, 72, 145 } );
		const std::string tag = "V U L K A N   1 . 3";
		if ( ruleEnd > uint32_t( tag.size() ) + ruleStart )
			hi.writeString( { ruleEnd - uint32_t( tag.size() ), by + 8 }, tag, { 210, 195, 240 } );
	}

	void spawnVioletBanner( textLayer_t& fg, textLayer_t& shadow, uint32_t bx, uint32_t by, uint32_t boxW ) {
		fg.stopWorkers();
		shadow.stopWorkers();
		if ( shadow.rows < by + 10 || shadow.cols < bx + boxW ) return;
		for ( uint32_t r = 0; r < 8; ++r ) {
			for ( uint32_t c = 0; c + 2 < boxW; ++c ) {
				glm::uvec2 pos{ bx + 1 + c, by + 1 + r };
				uint32_t phase = c * 7u + r * 17u;
				shadow.spawnCellWorker( pos, [ phase, c, r ]( std::stop_token st, textLayer_t& sh, glm::uvec2 p ) {
					for ( uint32_t tick = phase; !st.stop_requested(); ++tick ) {
						float w1 = 0.5f + 0.5f * std::sin( float( tick ) * 0.08f + float( c ) * 0.15f );
						float w2 = 0.5f + 0.5f * std::cos( float( tick ) * 0.05f - float( r ) * 0.35f );
						float v	 = w1 * w2;
						sh.writeCChar(
						    p, cChar_t( { int( 20 + 34 * v ), int( 10 + 16 * v ), int( 38 + 58 * v ) }, cp437::FILL_100 ) );
						std::this_thread::sleep_for( std::chrono::milliseconds( 50 ) );
					}
				} );
			}
		}
	}

	static float bayer( uint32_t x, uint32_t y ) {
		static constexpr uint8_t m[ 4 ][ 4 ] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
		return ( float( m[ y & 3 ][ x & 3 ] ) + 0.5f ) / 16.f;
	}
	static uint8_t ditherBg( float a, uint32_t x, uint32_t y ) {
		a += ( bayer( x, y ) - 0.5f ) * 0.18f;
		if ( a >= 0.82f ) return cp437::FILL_100;
		if ( a >= 0.60f ) return cp437::FILL_75;
		if ( a >= 0.38f ) return cp437::FILL_50;
		if ( a >= 0.16f ) return cp437::FILL_25;
		return 0;
	}
	void drawObsidianPanel( textLayer_t& bg, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, float a = 1.f ) {
		for ( uint32_t y = y0; y <= y1 && y < bg.rows; ++y )
			for ( uint32_t x = x0; x <= x1 && x < bg.cols; ++x ) {
				bool e = x == x0 || x == x1 || y == y0 || y == y1;
				if ( uint8_t g = ditherBg( e ? a * .85f : a, x, y ) )
					bg.writeCChar( { x, y }, cChar_t( e ? glm::ivec3{ 30, 20, 48 } : glm::ivec3{ 16, 12, 26 }, g ) );
			}
	}
	static void ditherLayer( textLayer_t& l, float a ) {
		if ( a >= 0.999f ) return;
		for ( uint32_t y = 0; y < l.rows; ++y )
			for ( uint32_t x = 0; x < l.cols; ++x ) {
				auto& c = l.buffer[ y * l.cols + x ];
				if ( !c.glyph || c.glyph == ' ' ) continue;
				float th = bayer( x, y );
				if ( a <= th )
					c.glyph = ' ';
				else if ( a < th + 0.14f && ( c.glyph == cp437::FILL_100 || c.glyph == cp437::FILL_75 ) )
					c.glyph = cp437::FILL_25;
			}
	}
	void drainLogBus( uint64_t now ) {
		std::vector< cui::toast_t > fresh;
		{
			std::lock_guard lk( cui::logBus_t::get().mtx );
			fresh.swap( cui::logBus_t::get().q );
		}
		for ( auto& m : fresh ) {
			m.ms = now;
			fmt::print( "[{}] {}\n", m.tag, m.msg );
			history.push_back( csb.timestamp()
					       .append( " [", 1 )
					       .append( m.tag, m.col )
					       .append( "] ", 1 )
					       .append( m.msg, glm::ivec3{ 230, 222, 245 } )
					       .flush() );
			toasts.push_back( std::move( m ) );
			if ( toasts.size() > 6 ) toasts.erase( toasts.begin() );
		}
	}
	void drawToasts( textLayer_t& bg, textLayer_t& fg, textLayer_t& body, uint64_t now ) {
		drainLogBus( now );
		toasts.erase( std::remove_if( toasts.begin(), toasts.end(), [ now ]( auto& m ) { return float( now - m.ms ) * .001f >= 4.3f; } ),
			      toasts.end() );
		uint32_t row = fg.rows > 0 ? fg.rows - 1 : 0;
		for ( int i = int( toasts.size() ) - 1; i >= 0 && row >= 2; --i, --row ) {
			auto& m	   = toasts[ i ];
			float age  = float( now - m.ms ) * .001f;
			float a	   = age <= 3.2f ? 1.f : std::max( 0.f, 1.f - ( age - 3.2f ) / 1.1f );
			uint32_t w = std::min< uint32_t >( uint32_t( m.msg.size() ) + 13, fg.cols - 2 );
			for ( uint32_t x = 1; x <= w; ++x )
				if ( uint8_t g = ditherBg( a * .92f, x, row ) ) bg.writeCChar( { x, row }, cChar_t( { 18, 13, 30 }, g ) );
			if ( a > bayer( 1, row ) ) fg.writeChar( { 1, row }, cp437::VERTICAL_SINGLE, m.col );
			auto ln = csb.append( " [", glm::ivec3{ 120, 105, 155 } )
				      .append( m.tag, m.col )
				      .append( "] ", glm::ivec3{ 120, 105, 155 } )
				      .append( m.msg, glm::ivec3{ 235, 228, 248 } )
				      .flush();
			for ( uint32_t c = 0; c < ln.size() && c + 2 <= w; ++c )
				if ( a > bayer( 2 + c, row ) ) body.writeCChar( { 2 + c, row }, ln[ c ] );
		}
	}
	static glm::ivec3 usageColor( float u ) {
		u = std::clamp( u, 0.0f, 1.0f );
		if ( u < 0.50f ) {
			float t = u * 2.0f;
			return { int( 95 + 145 * t ), int( 230 - 20 * t ), int( 165 - 75 * t ) };
		}
		float t = ( u - 0.50f ) * 2.0f;
		return { int( 240 + 15 * t ), int( 210 - 125 * t ), int( 90 + 35 * t ) };
	}

	void drawSystemMonitor( textLayer_t& bg, textLayer_t& fg, textLayer_t& bd, textLayer_t& hi, uint32_t fW, uint32_t cH, uint64_t now ) {
		sysMon.update( now, 150 );
		const uint32_t nThreads = uint32_t( sysMon.coreUsage.size() );
		const uint32_t nCores	= uint32_t( sysMon.physicalCoreUsage.size() );
		if ( nThreads == 0 || nCores == 0 || cH < 10 || fW < 62 ) return;

		constexpr uint32_t GRID_W = 32u;
		const uint32_t coreRows	  = ( nCores + GRID_W - 1u ) / GRID_W;
		const uint32_t thrRows	  = ( nThreads + GRID_W - 1u ) / GRID_W;
		const uint32_t rightH	  = 1u + coreRows + 1u + thrRows;
		const uint32_t innerH	  = std::max< uint32_t >( 5u, rightH );
		const uint32_t statsW	  = 20u;
		const uint32_t boxW	  = statsW + GRID_W + 3u;
		if ( fW <= boxW + 30u || cH <= innerH + 3u ) return;

		const uint32_t x1   = fW - 2u;
		const uint32_t x0   = x1 - boxW + 1u;
		const uint32_t y0   = 1u;
		const uint32_t y1   = y0 + innerH + 1u;
		const uint32_t sx   = x0 + 2u;
		const uint32_t sepX = sx + 18u;
		const uint32_t gx0  = sepX + 2u;

		bg.drawRectConstant( { x0, y0 }, { x1, y1 }, cChar_t( { 20, 15, 34 }, cp437::FILL_100 ) );
		fg.drawBox( { x0, y0 }, { x1, y1 }, { 115, 85, 185 }, false );
		fg.writeChar( { sepX, y0 }, 194, { 115, 85, 185 } );
		fg.writeChar( { sepX, y1 }, 193, { 115, 85, 185 } );
		for ( uint32_t y = y0 + 1u; y < y1; ++y )
			fg.writeChar( { sepX, y }, cp437::VERTICAL_SINGLE, { 95, 72, 145 } );

		const uint32_t midY = y0 + 1u + coreRows;
		fg.writeChar( { sepX, midY }, 195, { 95, 72, 145 } );
		fg.writeChar( { x1, midY }, 180, { 95, 72, 145 } );
		for ( uint32_t x = sepX + 1u; x < x1; ++x )
			fg.writeChar( { x, midY }, cp437::HORIZONTAL_SINGLE, { 75, 58, 118 } );

		hi.writeString( { x0 + 2u, y0 }, " SYS ", { 215, 185, 255 } );
		std::string coreHdr = fmt::format( " CORES ({}C) ", nCores );
		std::string thrHdr  = fmt::format( " THREADS ({}T) ", nThreads );
		hi.writeString( { gx0, y0 }, coreHdr, { 215, 185, 255 } );
		hi.writeString( { gx0, midY }, thrHdr, { 155, 215, 255 } );
		hi.writeString( { x0 + 2u, y1 }, " UPTIME ", { 165, 145, 215 } );

		auto drawMeter = [ & ]( uint32_t rx, uint32_t ry, uint32_t w, float frac, glm::ivec3 col ) {
			uint32_t filled = uint32_t( std::round( std::clamp( frac, 0.0f, 1.0f ) * float( w ) ) );
			for ( uint32_t i = 0; i < w; ++i ) {
				if ( i < filled )
					hi.writeCChar( { rx + i, ry }, cChar_t( col, cp437::FILL_100 ) );
				else
					fg.writeCChar( { rx + i, ry }, cChar_t( { 45, 36, 68 }, cp437::FILL_25 ) );
			}
		};

		bd.writeString( { sx, y0 + 1u }, "CPU", { 165, 150, 200 } );
		hi.writeString( { sx + 11u, y0 + 1u }, fmt::format( "{:5.1f}%", sysMon.totalCpuPct * 100.0f ), usageColor( sysMon.totalCpuPct ) );
		drawMeter( sx, y0 + 2u, 17u, sysMon.totalCpuPct, usageColor( sysMon.totalCpuPct ) );

		bd.writeString( { sx, y0 + 3u }, "RAM", { 165, 150, 200 } );
		hi.writeString( { sx + 11u, y0 + 3u }, fmt::format( "{:5.1f}%", sysMon.memPct * 100.0f ), usageColor( sysMon.memPct ) );
		drawMeter( sx, y0 + 4u, 17u, sysMon.memPct, usageColor( sysMon.memPct ) );
		bd.writeString( { sx, y0 + 5u }, fmt::format( "{:.1f}/{:.1f} GB", sysMon.memUsedGB, sysMon.memTotalGB ), { 130, 225, 245 } );

		uint32_t upSec = uint32_t( now / 1000ull );
		bd.writeString( { sx + 9u, y1 }, fmt::format( " {:02d}:{:02d}:{:02d} ", upSec / 3600u, ( upSec / 60u ) % 60u, upSec % 60u ),
				{ 175, 160, 215 } );

		// CP437 bottom-anchored vertical bar levels from codepage437.png: '_' (95), '▬' (22), '▄' (220), '█' (219)
		auto barGlyph = []( float u ) -> uint8_t {
			if ( u > 0.72f ) return 219u;
			if ( u > 0.38f ) return 220u;
			if ( u > 0.12f ) return 22u;
			return 95u;
		};

		const int hovX = ( lastMousePx.x >= 0 ) ? ( lastMousePx.x / 8 ) : -1;
		const int hovY = ( lastMousePx.y >= 0 ) ? ( lastMousePx.y / 16 ) : -1;
		std::string tooltipText;

		for ( uint32_t c = 0; c < nCores; ++c ) {
			uint32_t gx = gx0 + ( c % GRID_W );
			uint32_t gy = y0 + 1u + ( c / GRID_W );
			float u	    = sysMon.physicalCoreUsage[ c ];
			bool isHov  = ( hovX == int( gx ) && hovY == int( gy ) );
			bg.writeCChar( { gx, gy }, cChar_t( isHov ? glm::ivec3{ 62, 46, 98 } : glm::ivec3{ 30, 24, 48 }, cp437::FILL_100 ) );
			hi.writeCChar( { gx, gy }, cChar_t( isHov ? glm::ivec3{ 255, 248, 255 } : usageColor( u ), barGlyph( u ) ) );
			if ( isHov ) {
				std::string tList;
				for ( size_t ti = 0; ti < sysMon.coreThreads[ c ].size(); ++ti ) {
					uint32_t tid = sysMon.coreThreads[ c ][ ti ];
					float tu     = ( tid < sysMon.coreUsage.size() ) ? sysMon.coreUsage[ tid ] * 100.0f : 0.0f;
					tList += fmt::format( "{}T{:02d}:{:.0f}%", ti > 0 ? " " : "", tid, tu );
				}
				tooltipText = fmt::format( " Core {:02d}: {:5.1f}% [{}] ", c, u * 100.0f, tList );
			}
		}

		for ( uint32_t t = 0; t < nThreads; ++t ) {
			uint32_t gx = gx0 + ( t % GRID_W );
			uint32_t gy = midY + 1u + ( t / GRID_W );
			float u	    = sysMon.coreUsage[ t ];
			bool isHov  = ( hovX == int( gx ) && hovY == int( gy ) );
			bg.writeCChar( { gx, gy }, cChar_t( isHov ? glm::ivec3{ 62, 46, 98 } : glm::ivec3{ 30, 24, 48 }, cp437::FILL_100 ) );
			hi.writeCChar( { gx, gy }, cChar_t( isHov ? glm::ivec3{ 255, 248, 255 } : usageColor( u ), barGlyph( u ) ) );
			if ( isHov ) {
				uint32_t pCore = ( t < sysMon.threadToCore.size() ) ? sysMon.threadToCore[ t ] : 0u;
				tooltipText    = fmt::format( " Thread {:02d}: {:5.1f}% (Core {:02d}) ", t, u * 100.0f, pCore );
			}
		}

		uint32_t infoY = y1 + 1u;
		if ( infoY + 1u < cH ) {
			std::string line = !tooltipText.empty() ? tooltipText : ( sysMon.cpuBrand.empty() ? "" : ( " " + sysMon.cpuBrand + " " ) );
			if ( !line.empty() ) {
				if ( line.size() > boxW ) line = line.substr( 0, boxW );
				uint32_t lx = x1 - uint32_t( line.size() ) + 1u;
				bg.drawRectConstant(
				    { lx, infoY }, { x1, infoY },
				    cChar_t( !tooltipText.empty() ? glm::ivec3{ 42, 30, 72 } : glm::ivec3{ 22, 16, 36 }, cp437::FILL_100 ) );
				hi.writeString( { lx, infoY }, line,
						!tooltipText.empty() ? glm::ivec3{ 248, 238, 255 } : glm::ivec3{ 165, 152, 205 } );
			}
		}
	}

	void draw( textRenderer_t& tr ) {
		auto *bg = tr.getLayer( "termBg" ), *fg = tr.getLayer( "termFg" ), *sh = tr.getLayer( "termShadow" ), *hi = tr.getLayer( "termHi" );
		auto* bd  = tr.getLayer( "termBody" ) ? tr.getLayer( "termBody" ) : fg;
		auto *tBg = tr.getLayer( "toastBg" ), *tFg = tr.getLayer( "toastFg" ), *tSh = tr.getLayer( "toastShadow" ),
		     *tHi = tr.getLayer( "toastHi" );
		auto* tBd = tr.getLayer( "toastBody" ) ? tr.getLayer( "toastBody" ) : tFg;
		if ( !bg || !sh || !fg || !hi ) return;
		bg->clear();
		fg->clear();
		bd->clear();
		hi->clear();
		if ( tBg ) tBg->clear();
		if ( tFg ) tFg->clear();
		if ( tBd ) tBd->clear();
		if ( tHi ) tHi->clear();
		const uint64_t now = SDL_GetTicks();
		drainLogBus( now );
		float dt	 = lastFrameTicksMs ? std::min( .1f, float( now - lastFrameTicksMs ) * .001f ) : .016f;
		lastFrameTicksMs = now;
		float tgt	 = active ? 1.f : 0.f;
		guakeSlide += ( tgt - guakeSlide ) * std::min( 1.f, dt * 16.f );
		if ( std::abs( tgt - guakeSlide ) < .005f ) guakeSlide = tgt;
		if ( tBg && tFg && tSh && tBd && tHi ) {
			if ( !bootTicksMs ) bootTicksMs = now;
			float el = float( now - bootTicksMs ) * .001f;
			if ( !active && guakeSlide <= .005f && el < 7.1f ) {
				float a	    = el <= 5.5f ? 1.f : std::max( 0.f, 1.f - ( el - 5.5f ) / 1.6f );
				uint32_t pW = std::min< uint32_t >( 82, tFg->cols - 2 );
				uint32_t fR = std::min< uint32_t >( uint32_t( systemFeed.size() ), tFg->rows > 15 ? tFg->rows - 15 : 0 );
				uint32_t pH = 12 + fR, bx = 1;
				uint32_t by = tFg->rows > pH + 1 ? tFg->rows - pH - 1 : 0;
				drawObsidianPanel( *tBg, bx, by, bx + pW - 1, by + pH - 1, a );
				tFg->drawBox( { bx, by }, { bx + pW - 1, by + pH - 1 }, { 95, 72, 145 }, false );
				drawHeaderBox( *tFg, *tHi, bx + 1, by + 1, pW - 2 );
				if ( bannerDirty || tSh->cellWorkers.empty() ) {
					tSh->clear();
					spawnVioletBanner( *tFg, *tSh, bx + 1, by + 1, pW - 2 );
					bannerDirty = false;
				}
				uint32_t y = by + 11;
				for ( uint32_t x = bx + 2; x < bx + pW - 2; ++x )
					tFg->writeChar( { x, y }, cp437::HORIZONTAL_SINGLE, { 95, 72, 145 } );
				y++;
				for ( size_t i = 0; i < systemFeed.size() && y < by + pH - 1; ++i, ++y )
					tBd->writeCCharVector( { bx + 1, y }, { bx + pW - 2, y + 1 }, systemFeed[ i ] );
				std::string h = " [F10/F12] Violet Console ";
				tHi->writeString( { bx + pW - uint32_t( h.size() ) - 2, by + pH - 1 }, h, { 165, 130, 230 } );
				ditherLayer( *tFg, a );
				ditherLayer( *tBd, a );
				ditherLayer( *tHi, a );
				ditherLayer( *tSh, a );
			} else if ( !tSh->cellWorkers.empty() ) {
				tSh->stopWorkers();
				tSh->clear();
			}
			drawToasts( *tBg, *tFg, *tBd, now );
		}
		if ( !active && guakeSlide <= .005f ) {
			lastConsolePixelH = 0.f;
			return;
		}
		float hFrac	  = cvars.isValid( "con_height" ) ? std::clamp( cvars[ "con_height" ].data.x, 0.15f, 0.95f ) : 0.48f;
		uint32_t fW	  = fg->cols;
		uint32_t tH	  = std::max< uint32_t >( 6, uint32_t( float( fg->rows ) * hFrac ) );
		uint32_t cH	  = uint32_t( float( tH ) * guakeSlide );
		lastConsolePixelH = fg->rows > 0 ? float( cH ) / float( fg->rows ) : 0.f;
		if ( cH < 3 || fW < 10 ) return;
		float cAlpha = cvars.isValid( "con_alpha" ) ? std::clamp( cvars[ "con_alpha" ].data.x, 0.15f, 1.0f ) : 1.0f;
		if ( cAlpha >= 0.99f ) {
			bg->drawRectConstant( { 0, 0 }, { fW - 1, cH - 1 }, cChar_t( { 14, 11, 24 }, cp437::FILL_100 ) );
		} else {
			for ( uint32_t y = 0; y < cH; ++y )
				for ( uint32_t x = 0; x < fW; ++x )
					if ( uint8_t g = ditherBg( cAlpha, x, y ) ) bg->writeCChar( { x, y }, cChar_t( { 14, 11, 24 }, g ) );
		}
		hi->writeString( { 2, 0 }, "VIOLET CONSOLE", { 195, 150, 255 } );
		std::string rh = "Wheel/PgUp/PgDn Scroll | F10/F12 Toggle";
		hi->writeString( { fW - uint32_t( rh.size() ) - 2, 0 }, rh, { 115, 100, 150 } );
		for ( uint32_t x = 0; x < fW; ++x )
			fg->writeChar( { x, cH - 1 }, cp437::HORIZONTAL_SINGLE, { 135, 95, 220 } );
		drawSystemMonitor( *bg, *fg, *bd, *hi, fW, cH, now );
		uint32_t pY = cH - 2;
		int idx	    = int( history.size() ) - 1 - scrollOffset;
		for ( uint32_t r = pY - 1; r >= 1 && idx >= 0; --r, --idx ) {
			bd->writeCCharVector( { 2, r }, { fW - 2, r + 1 }, history[ idx ] );
			if ( r == 1 ) break;
		}
		auto pr = csb.timestamp().append( " > ", 2 ).append( currentLine, 4 ).flush();
		fg->writeCCharVector( { 2, pY }, { fW - 2, pY + 1 }, pr );
		float bl = 0.5f + 0.5f * std::sin( float( now ) * 0.008f );
		hi->writeCChar( { 2 + 13 + uint32_t( cursorX ), pY }, cChar_t( glm::vec3( csb.colorsets[ csb.selectedPalette ][ 3 ] ) * bl, '_' ) );
	}
};
#endif