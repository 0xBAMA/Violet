#ifndef HYPERBOLICGRAPH_H
#define HYPERBOLICGRAPH_H

#include "capsuleRenderer.h"
#include "inputHandler.h"
#include "lineRenderer.h"
#include "sphereRenderer.h"
#include "textRenderer.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

enum class walrusMode_e { SOURCE_LINES, ALL_FILES_BYTES };

struct walrusTheme_t {
	glm::ivec3 bg{ 16, 12, 26 };
	glm::ivec3 border{ 135, 95, 220 };
	glm::ivec3 header{ 220, 195, 255 };
	glm::ivec3 meta{ 175, 225, 255 };
	glm::ivec3 text{ 228, 222, 242 };
	glm::ivec3 lineNum{ 105, 92, 140 };
	glm::ivec3 keyword{ 213, 60, 106 };
	glm::ivec3 type{ 165, 135, 255 };
	glm::ivec3 str{ 255, 130, 116 };
	glm::ivec3 comment{ 115, 105, 145 };
	glm::ivec3 number{ 130, 225, 245 };
	glm::ivec3 preproc{ 245, 200, 110 };
};

struct walrusNode_t {
	int parent = -1, depth = 0;
	bool isDir	   = false;
	uint64_t metric	   = 0;
	uint64_t sizeBytes = 0;
	uint64_t lineCount = 0;
	float baseRadius   = 0.0f;
	float labelAlpha   = 0.0f;
	bool labelTarget   = false;
	std::string name, relPath, ext;
	std::filesystem::path fullPath;
	glm::vec3 restPos{ 0.0f }, pos{ 0.0f }, vel{ 0.0f };
	glm::vec3 color{ 0.6f, 0.85f, 1.0f };
	std::vector< int > children;
};

struct walrusEdge_t {
	int a = 0, b = 0;
};

struct walrusView_t {
	bool active	  = false;
	walrusMode_e mode = walrusMode_e::SOURCE_LINES;
	std::filesystem::path rootPath;
	std::vector< walrusNode_t > nodes;
	std::vector< walrusEdge_t > edges;
	std::vector< int > sphereToNode;
	int selectedNode = -1, activeGizmo = 0, hoveredNode = -1, hoveredGizmo = 0;
	glm::vec3 grabVec{ 0.0f, 0.0f, 1.0f };
	uint64_t lastEmptyClickMs = 0;
	ivec2 lastEmptyClickPos{ 0, 0 };
	bool dragging	      = false;
	glm::quat orientation = glm::angleAxis( 0.25f, glm::vec3( 0, 1, 0 ) ) * glm::angleAxis( 0.18f, glm::vec3( 1, 0, 0 ) );
	glm::vec3 focus{ 0.0f }, targetFocus{ 0.0f };
	float springK = 26.0f, damping = 7.2f, nodeScale = 1.0f, sphereScale = 0.82f;
	float sphereOffsetX = -0.74f;
	float zoomRatio() const { return sphereScale / 0.82f; }
	walrusTheme_t theme{};
	uint32_t folderTexId = bindless::INVALID_HANDLE;

	int cachedNode = -1;
	std::vector< std::string > cachedLines;
	int scrollY	     = 0;
	int scrollX	     = 0;
	float wheelAccumY    = 0.0f;
	float wheelAccumX    = 0.0f;
	uint32_t lastViewW   = 40;
	uint32_t lastViewH   = 20;
	uint32_t lastScreenW = 1600;
	uint32_t lastScreenH = 900;
	float lastDt	     = 0.016f;

	struct labelHitRect_t {
		int x0, y0, x1, y1, nodeIdx;
	};
	std::vector< labelHitRect_t > labelHitRects;
	std::vector< spherePoint_t > sphereScratch;
	std::vector< lineVert_t > lineScratch;
	std::vector< capsuleParam_t > capsuleScratch;
	static constexpr uint32_t GIZMO_PICK_BASE = 0x40000000u;

	static glm::vec3 mobiusAdd( glm::vec3 a, glm::vec3 b ) {
		float a2 = glm::dot( a, a ), b2 = glm::dot( b, b ), ab = glm::dot( a, b );
		float denom = std::max( 1e-5f, 1.0f + 2.0f * ab + a2 * b2 );
		return ( ( 1.0f + 2.0f * ab + b2 ) * a + ( 1.0f - a2 ) * b ) / denom;
	}

	static bool isDefaultExcludedDir( const std::string& n ) {
		return ( n == ".git" || n == "third_party" || n == "assets" || n == "captures" || n == "build" || n == ".cache" );
	}

	static bool isSourceTextFile( const std::filesystem::path& p ) {
		std::string fn = p.filename().string();
		if ( fn == "CMakeLists.txt" || fn == "LICENSE" || fn == ".gitignore" || fn == ".gitattributes" || fn == ".clang-format" ) return true;
		std::string e = p.extension().string();
		for ( auto& c : e )
			c = char( std::tolower( static_cast< unsigned char >( c ) ) );
		return ( e == ".cpp" || e == ".c" || e == ".cc" || e == ".cxx" || e == ".h" || e == ".hpp" || e == ".inl" || e == ".glsl" ||
			 e == ".vert" || e == ".frag" || e == ".comp" || e == ".geom" || e == ".tesc" || e == ".tese" || e == ".hlsl" ||
			 e == ".cmake" || e == ".yaml" || e == ".yml" || e == ".json" || e == ".toml" || e == ".ini" || e == ".cfg" || e == ".md" ||
			 e == ".markdown" || e == ".txt" || e == ".rst" || e == ".xml" || e == ".py" || e == ".sh" || e == ".bat" || e == ".ps1" );
	}

	static uint64_t countLines( const std::filesystem::path& p ) {
		std::ifstream in( p, std::ios::binary );
		if ( !in.is_open() ) return 1;
		std::string s( ( std::istreambuf_iterator< char >( in ) ), std::istreambuf_iterator< char >() );
		return s.empty() ? 0 : uint64_t( std::count( s.begin(), s.end(), '\n' ) ) + 1;
	}
	static glm::vec3 colorForExt( const std::string& rawExt ) {
		std::string ext = rawExt;
		for ( auto& c : ext )
			c = char( std::tolower( static_cast< unsigned char >( c ) ) );
		if ( ext == ".vert" || ext == ".frag" || ext == ".comp" || ext == ".glsl" || ext == ".geom" || ext == ".hlsl" )
			return { 1.00f, 0.37f, 0.69f };
		if ( ext == ".cpp" || ext == ".c" || ext == ".cc" || ext == ".cxx" ) return { 0.32f, 0.73f, 1.00f };
		if ( ext == ".h" || ext == ".hpp" || ext == ".inl" ) return { 0.73f, 0.51f, 1.00f };
		if ( ext == ".ps1" || ext == ".sh" || ext == ".py" || ext == ".cmake" || ext == ".bat" ) return { 0.31f, 0.92f, 0.61f };
		if ( ext == ".yaml" || ext == ".yml" || ext == ".json" || ext == ".toml" || ext == ".ini" || ext == ".cfg" )
			return { 1.00f, 0.78f, 0.29f };
		if ( ext == ".md" || ext == ".markdown" || ext == ".txt" || ext == ".rst" ) return { 1.00f, 0.57f, 0.41f };
		return { 0.58f, 0.86f, 0.94f };
	}

	static glm::ivec3 uiColorForExt( const std::string& rawExt ) {
		glm::vec3 c = colorForExt( rawExt ) * 255.0f + 0.5f;
		return { int( c.r ), int( c.g ), int( c.b ) };
	}

	void loadSelectedFileCache() {
		if ( cachedNode == selectedNode ) return;
		cachedNode = selectedNode;
		cachedLines.clear();
		scrollY = 0;
		scrollX = 0;
		if ( selectedNode < 0 || selectedNode >= int( nodes.size() ) ) return;
		const auto& n = nodes[ selectedNode ];
		if ( n.isDir || n.fullPath.empty() ) return;
		std::ifstream in( n.fullPath, std::ios::binary );
		if ( !in.is_open() ) return;
		std::string line;
		while ( std::getline( in, line ) ) {
			if ( !line.empty() && line.back() == '\r' ) line.pop_back();
			std::string expanded;
			expanded.reserve( line.size() + 8 );
			for ( unsigned char ch : line ) {
				if ( ch == '\t' )
					expanded.append( "    " );
				else if ( ch >= 32 )
					expanded.push_back( char( ch ) );
			}
			cachedLines.push_back( std::move( expanded ) );
		}
	}

	bool open( const std::filesystem::path& targetPath, walrusMode_e scanMode, bool applyDefaultExcludes = true ) {
		namespace fs = std::filesystem;
		std::error_code ec;
		if ( !fs::exists( targetPath, ec ) ) return false;

		rootPath     = fs::weakly_canonical( targetPath, ec );
		mode	     = scanMode;
		active	     = true;
		selectedNode = 0;
		cachedNode   = -1;
		cachedLines.clear();
		scrollY	    = 0;
		scrollX	    = 0;
		activeGizmo = 0;
		dragging    = false;
		focus = targetFocus = glm::vec3( 0.0f );
		nodes.clear();
		edges.clear();

		walrusNode_t root{};
		root.isDir    = fs::is_directory( rootPath, ec );
		root.name     = rootPath.filename().string();
		root.relPath  = ".";
		root.fullPath = rootPath;
		root.color    = { 0.48f, 0.48f, 0.52f };
		nodes.push_back( std::move( root ) );

		auto scanDir = [ & ]( auto& self, int parentIdx, const fs::path& dir, int depth ) -> void {
			std::vector< fs::directory_entry > entries;
			for ( const auto& ent : fs::directory_iterator( dir, fs::directory_options::skip_permission_denied, ec ) ) {
				std::string fn = ent.path().filename().string();
				if ( ent.is_directory( ec ) ) {
					if ( applyDefaultExcludes && isDefaultExcludedDir( fn ) ) continue;
					entries.push_back( ent );
				} else if ( ent.is_regular_file( ec ) ) {
					if ( mode == walrusMode_e::SOURCE_LINES && !isSourceTextFile( ent.path() ) ) continue;
					entries.push_back( ent );
				}
			}
			std::sort( entries.begin(), entries.end(),
				   []( const auto& a, const auto& b ) { return a.path().filename().string() < b.path().filename().string(); } );

			for ( const auto& ent : entries ) {
				bool isDir = ent.is_directory( ec );
				walrusNode_t n{};
				n.parent   = parentIdx;
				n.depth	   = depth;
				n.isDir	   = isDir;
				n.name	   = ent.path().filename().string();
				n.fullPath = ent.path();
				auto rel   = fs::relative( ent.path(), rootPath, ec );
				n.relPath  = ( !ec && !rel.empty() ) ? rel.generic_string() : n.name;
				n.ext	   = ent.path().extension().string();
				if ( isDir ) {
					n.color = { 0.48f, 0.48f, 0.52f };
				} else {
					n.sizeBytes  = uint64_t( fs::file_size( ent.path(), ec ) );
					n.lineCount  = isSourceTextFile( ent.path() ) ? countLines( ent.path() ) : 0;
					n.metric     = ( mode == walrusMode_e::SOURCE_LINES ) ? n.lineCount : n.sizeBytes;
					float logVal = std::log2( float( std::max< uint64_t >( 1u, n.metric ) ) + 1.0f );
					n.baseRadius = ( mode == walrusMode_e::SOURCE_LINES )
							   ? std::clamp( 0.011f + logVal * 0.0032f, 0.012f, 0.048f )
							   : std::clamp( 0.010f + logVal * 0.0018f, 0.011f, 0.050f );
					n.color	     = colorForExt( n.ext );
				}
				int idx = int( nodes.size() );
				nodes[ parentIdx ].children.push_back( idx );
				nodes.push_back( std::move( n ) );
				edges.push_back( { parentIdx, idx } );
				if ( isDir ) self( self, idx, ent.path(), depth + 1 );
			}
		};

		if ( nodes[ 0 ].isDir ) {
			scanDir( scanDir, 0, rootPath, 1 );
		} else {
			nodes[ 0 ].sizeBytes  = uint64_t( fs::file_size( rootPath, ec ) );
			nodes[ 0 ].lineCount  = isSourceTextFile( rootPath ) ? countLines( rootPath ) : 0;
			nodes[ 0 ].metric     = ( mode == walrusMode_e::SOURCE_LINES ) ? nodes[ 0 ].lineCount : nodes[ 0 ].sizeBytes;
			nodes[ 0 ].baseRadius = 0.030f;
		}

		std::vector< float > weight( nodes.size(), 1.0f );
		auto calcWeight = [ & ]( auto& self, int idx ) -> float {
			float w = 1.0f;
			for ( int c : nodes[ idx ].children )
				w += self( self, c );
			weight[ idx ] = w;
			return w;
		};
		calcWeight( calcWeight, 0 );

		auto layout = [ & ]( auto& self, int idx, glm::vec3 dir, float coneAngle ) -> void {
			const auto& kids = nodes[ idx ].children;
			if ( kids.empty() ) return;
			glm::vec3 up = ( std::abs( dir.y ) < 0.95f ) ? glm::vec3( 0, 1, 0 ) : glm::vec3( 1, 0, 0 );
			glm::vec3 t1 = glm::normalize( glm::cross( dir, up ) );
			glm::vec3 t2 = glm::cross( dir, t1 );
			int count    = int( kids.size() );
			for ( int i = 0; i < count; ++i ) {
				int cIdx    = kids[ i ];
				float hDist = std::tanh( 0.44f * float( nodes[ cIdx ].depth ) );
				float phi   = 6.2831853f * ( float( i ) + 0.5f ) / float( count );
				float ring  = ( nodes[ idx ].depth == 0 )
						  ? std::acos( 1.0f - 2.0f * ( float( i ) + 0.5f ) / float( count ) )
						  : coneAngle * ( 0.55f + 0.45f * ( float( ( i * 7 + 3 ) % count ) / float( count ) ) );
				glm::vec3 cDir =
				    glm::normalize( dir * std::cos( ring ) + ( t1 * std::cos( phi ) + t2 * std::sin( phi ) ) * std::sin( ring ) );
				nodes[ cIdx ].restPos = nodes[ cIdx ].pos = cDir * hDist;
				self( self, cIdx, cDir, std::max( 0.24f, coneAngle * 0.56f ) );
			}
		};
		layout( layout, 0, glm::vec3( 0, 1, 0 ), 0.95f );
		return true;
	}

	void applyNavigationImpulse( glm::vec3 deltaFocus ) {
		float mag = glm::length( deltaFocus );
		if ( mag < 1e-4f ) return;
		glm::vec3 dir = deltaFocus / mag;
		for ( size_t i = 1; i < nodes.size(); ++i ) {
			glm::vec3 rel  = nodes[ i ].pos - focus;
			float dist     = glm::length( rel );
			float falloff  = std::exp( -dist * 2.2f );
			glm::vec3 side = rel - dir * glm::dot( rel, dir );
			float sLen     = glm::length( side );
			glm::vec3 sDir = ( sLen > 1e-4f ) ? ( side / sLen ) : glm::vec3( 0.0f );
			nodes[ i ].vel += ( -dir * ( mag * 1.6f ) + sDir * ( mag * 0.85f ) ) * falloff;
		}
	}

	void handlePick( uint32_t pickId, ivec2 mousePos ) {
		if ( !active ) return;
		uint64_t now = SDL_GetTicks();
		if ( ( pickId & GIZMO_PICK_BASE ) != 0u ) {
			int axis = int( pickId & 0xFFu );
			if ( axis >= 1 && axis <= 3 ) activeGizmo = axis;
			dragging	 = false;
			lastEmptyClickMs = 0;
			return;
		}
		if ( pickId > 0u ) {
			size_t idx = size_t( pickId - 1u );
			if ( idx < sphereToNode.size() ) {
				int nIdx = sphereToNode[ idx ];
				if ( nIdx >= 0 && nIdx < int( nodes.size() ) ) {
					glm::vec3 nextFocus = nodes[ nIdx ].pos;
					applyNavigationImpulse( nextFocus - targetFocus );
					selectedNode = nIdx;
					targetFocus  = nextFocus;
					loadSelectedFileCache();
				}
			}
			dragging	 = false;
			lastEmptyClickMs = 0;
			return;
		}
		dragging = true;
		int dx	 = mousePos.x - lastEmptyClickPos.x;
		int dy	 = mousePos.y - lastEmptyClickPos.y;
		if ( lastEmptyClickMs != 0 && ( now - lastEmptyClickMs ) < 360 && ( dx * dx + dy * dy ) <= 64 ) {
			applyNavigationImpulse( -targetFocus );
			selectedNode	 = -1;
			cachedNode	 = -1;
			targetFocus	 = glm::vec3( 0.0f );
			dragging	 = false;
			lastEmptyClickMs = 0;
		} else {
			lastEmptyClickMs  = now;
			lastEmptyClickPos = mousePos;
		}
	}

	int hitTestLabel( ivec2 mousePx ) const {
		if ( !active || lastScreenW == 0 || lastScreenH == 0 ) return -1;
		// tinyFont glyph size is 8x16 (from codepage437.png)
		int cellX = mousePx.x / 8;
		int cellY = mousePx.y / 16;
		for ( const auto& r : labelHitRects ) {
			if ( cellX >= r.x0 && cellX <= r.x1 && cellY >= r.y0 && cellY <= r.y1 ) return r.nodeIdx;
		}
		return -1;
	}
	void selectNodeByIndex( int nIdx ) {
		if ( nIdx < 0 || nIdx >= int( nodes.size() ) ) return;
		glm::vec3 nextFocus = nodes[ nIdx ].pos;
		applyNavigationImpulse( nextFocus - targetFocus );
		selectedNode = nIdx;
		targetFocus  = nextFocus;
		loadSelectedFileCache();
	}
	void updateHover( uint32_t pickId ) {
		hoveredNode  = -1;
		hoveredGizmo = 0;
		if ( !active || pickId == 0u ) return;
		if ( ( pickId & GIZMO_PICK_BASE ) != 0u ) {
			int axis = int( pickId & 0xFFu );
			if ( axis >= 1 && axis <= 3 ) hoveredGizmo = axis;
			return;
		}
		size_t idx = size_t( pickId - 1u );
		if ( idx < sphereToNode.size() ) hoveredNode = sphereToNode[ idx ];
	}

	void clampScroll() {
		int maxY = std::max( 0, int( cachedLines.size() ) - int( lastViewH ) );
		scrollY	 = std::clamp( scrollY, 0, maxY );
		int maxX = 0;
		for ( const auto& l : cachedLines )
			maxX = std::max( maxX, int( l.size() ) - int( lastViewW ) );
		scrollX = std::clamp( scrollX, 0, std::max( 0, maxX ) );
	}

	void update( float dt, const inputHandler_t& input, bool consoleOpen ) {
		if ( !active || nodes.empty() ) return;
		dt     = std::clamp( dt, 0.0005f, 0.05f );
		lastDt = dt;

		if ( !consoleOpen ) {
			vec2 wheel = input.getMouseWheel();
			if ( wheel.y != 0.0f || wheel.x != 0.0f ) {
				if ( input.getNormalizedMousePos().x < 0.60f ) {
					float zoomDelta = ( wheel.y != 0.0f ) ? wheel.y : -wheel.x;
					sphereScale	= std::clamp( sphereScale * std::pow( 1.12f, zoomDelta ), 0.35f, 1.95f );
				} else if ( input.shiftHeld() ) {
					float delta = ( wheel.x != 0.0f ) ? wheel.x : wheel.y;
					wheelAccumX -= delta * 6.0f;
					int steps = int( wheelAccumX );
					if ( steps != 0 ) {
						wheelAccumX -= float( steps );
						scrollX += steps;
						clampScroll();
					}
				} else {
					wheelAccumY -= wheel.y * 3.0f;
					int steps = int( wheelAccumY );
					if ( steps != 0 ) {
						wheelAccumY -= float( steps );
						scrollY += steps;
						clampScroll();
					}
				}
			}
			if ( input.getState4( KEY_PAGEUP ) == KEYSTATE_RISING ) {
				scrollY -= int( std::max( 1u, lastViewH - 2 ) );
				clampScroll();
			}
			if ( input.getState4( KEY_PAGEDOWN ) == KEYSTATE_RISING ) {
				scrollY += int( std::max( 1u, lastViewH - 2 ) );
				clampScroll();
			}
			if ( input.getState4( KEY_HOME ) == KEYSTATE_RISING ) {
				scrollY = 0;
				scrollX = 0;
			}
			if ( input.getState4( KEY_END ) == KEYSTATE_RISING ) {
				scrollY = int( cachedLines.size() );
				clampScroll();
			}

			int lmb = input.getState4( MOUSE_BUTTON_LEFT );
			int rmb = input.getState4( MOUSE_BUTTON_RIGHT );
			if ( lmb == KEYSTATE_FALLING || lmb == KEYSTATE_OFF ) {
				if ( activeGizmo != 0 ) hoveredGizmo = 0;
				activeGizmo = 0;
				dragging    = false;
			}
			if ( activeGizmo != 0 && lmb == KEYSTATE_ON ) {
				vec2 d = input.getMouseDelta();
				if ( d.x != 0.0f || d.y != 0.0f ) {
					glm::vec3 localAx( activeGizmo == 1 ? 1.0f : 0.0f, activeGizmo == 2 ? 1.0f : 0.0f,
							   activeGizmo == 3 ? 1.0f : 0.0f );
					glm::vec3 worldAx = glm::normalize( glm::mat3_cast( orientation ) * localAx );
					glm::vec3 tang3D  = glm::cross( worldAx, grabVec );
					glm::vec2 tang2D( tang3D.x, tang3D.y );
					float tLen = glm::length( tang2D );
					if ( tLen > 1e-4f ) {
						float proj   = glm::dot( glm::vec2( d.x, d.y ), tang2D / tLen );
						float ang    = proj * 0.0085f;
						glm::quat dq = glm::angleAxis( ang, worldAx );
						orientation  = glm::normalize( dq * orientation );
						grabVec	     = glm::normalize( dq * grabVec );
					}
				}
			} else if ( ( dragging && lmb == KEYSTATE_ON ) || rmb == KEYSTATE_ON ) {
				vec2 d = input.getMouseDelta();
				if ( d.x != 0.0f || d.y != 0.0f ) {
					glm::quat qY = glm::angleAxis( d.x * 0.0065f, glm::vec3( 0, 1, 0 ) );
					glm::quat qX = glm::angleAxis( d.y * 0.0065f, glm::vec3( 1, 0, 0 ) );
					orientation  = glm::normalize( qY * qX * orientation );
				}
			}
			if ( input.getState4( KEY_R ) == KEYSTATE_RISING ) {
				applyNavigationImpulse( -targetFocus );
				selectedNode = 0;
				cachedNode   = -1;
				targetFocus  = glm::vec3( 0.0f );
				sphereScale  = 0.82f;
				orientation  = glm::angleAxis( 0.25f, glm::vec3( 0, 1, 0 ) ) * glm::angleAxis( 0.18f, glm::vec3( 1, 0, 0 ) );
			}
		} else {
			activeGizmo = 0;
			dragging    = false;
		}

		if ( selectedNode >= 0 && selectedNode < int( nodes.size() ) ) targetFocus = nodes[ selectedNode ].pos;
		focus = glm::mix( focus, targetFocus, 1.0f - std::exp( -7.5f * dt ) );
		if ( glm::length( focus ) > 0.96f ) focus = glm::normalize( focus ) * 0.96f;

		for ( size_t i = 1; i < nodes.size(); ++i ) {
			auto& n = nodes[ i ];
			n.vel += ( ( n.restPos - n.pos ) * springK - n.vel * damping ) * dt;
			n.pos += n.vel * dt;
			float len = glm::length( n.pos );
			if ( len > 0.95f ) n.pos *= ( 0.95f / len );
		}
		for ( size_t i = 1; i < nodes.size(); ++i ) {
			if ( nodes[ i ].isDir ) continue;
			float ri = nodes[ i ].baseRadius * nodeScale * zoomRatio();
			for ( size_t j = i + 1; j < nodes.size(); ++j ) {
				if ( nodes[ j ].isDir ) continue;
				float minD     = ( ri + nodes[ j ].baseRadius * nodeScale * zoomRatio() ) * 1.65f;
				glm::vec3 diff = nodes[ j ].pos - nodes[ i ].pos;
				float d	       = glm::length( diff );
				if ( d > 1e-5f && d < minD ) {
					glm::vec3 push = ( diff / d ) * ( ( minD - d ) * 0.5f );
					nodes[ i ].pos -= push;
					nodes[ j ].pos += push;
					nodes[ i ].vel -= push * 4.0f;
					nodes[ j ].vel += push * 4.0f;
				}
			}
		}
	}

	void buildPrimitives( sphereRenderer_t& spheres, lineRenderer_t& lines, capsuleRenderer_t& capsules ) {
		if ( !active ) return;
		glm::mat3 rot = glm::mat3_cast( orientation );
		glm::vec3 shift( sphereOffsetX, 0.0f, 0.0f );
		sphereScratch.clear();
		sphereToNode.clear();
		std::vector< glm::vec3 > proj( nodes.size() );
		for ( size_t i = 0; i < nodes.size(); ++i ) {
			glm::vec3 h = mobiusAdd( -focus, nodes[ i ].pos );
			glm::vec3 p = ( rot * h ) * sphereScale + shift;
			proj[ i ]   = p;
			float r2 = glm::dot( h, h ), mag = std::max( 0.08f, 1.0f - r2 );
			bool sel = ( int( i ) == selectedNode ), hov = ( int( i ) == hoveredNode );
			if ( nodes[ i ].isDir ) {
				float r = 0.038f * nodeScale * zoomRatio() * mag * ( sel ? 1.35f : ( hov ? 1.22f : 1.0f ) );
				glm::vec3 col =
				    sel ? glm::vec3( 1.0f, 0.98f, 0.85f ) : ( hov ? glm::vec3( 1.0f ) : glm::vec3( 0.92f, 0.92f, 0.96f ) );
				sphereScratch.push_back( { glm::vec4( p, -r ), glm::vec4( col, 1.0f ) } );
				sphereToNode.push_back( int( i ) );
				continue;
			}
			float r	      = nodes[ i ].baseRadius * nodeScale * zoomRatio() * mag * ( sel ? 1.45f : ( hov ? 1.32f : 1.15f ) );
			glm::vec3 col = sel ? glm::mix( nodes[ i ].color, glm::vec3( 1.0f, 0.96f, 0.75f ), 0.55f )
					    : ( hov ? glm::mix( nodes[ i ].color, glm::vec3( 1.0f ), 0.35f ) : nodes[ i ].color );
			sphereScratch.push_back( { glm::vec4( p, r ), glm::vec4( col, 1.0f ) } );
			sphereToNode.push_back( int( i ) );
		}
		lineScratch.clear();
		capsuleScratch.clear();
		float zeroPick	      = capsuleParam_t::encodePick( 0u );
		auto nodeVisualRadius = [ & ]( int idx ) -> float {
			glm::vec3 h = mobiusAdd( -focus, nodes[ idx ].pos );
			float mag   = std::max( 0.08f, 1.0f - glm::dot( h, h ) );
			bool sel = ( idx == selectedNode ), hov = ( idx == hoveredNode );
			if ( nodes[ idx ].isDir ) return 0.038f * nodeScale * zoomRatio() * mag * ( sel ? 1.35f : ( hov ? 1.22f : 1.0f ) ) * 0.85f;
			return nodes[ idx ].baseRadius * nodeScale * zoomRatio() * mag * ( sel ? 1.45f : ( hov ? 1.32f : 1.15f ) ) * 0.85f;
		};
		for ( const auto& e : edges ) {
			glm::vec3 hA = mobiusAdd( -focus, nodes[ e.a ].pos );
			glm::vec3 hB = mobiusAdd( -focus, nodes[ e.b ].pos );
			glm::vec3 pA = ( rot * hA ) * sphereScale + shift;
			glm::vec3 pB = ( rot * hB ) * sphereScale + shift;

			float trimA    = nodeVisualRadius( e.a );
			float trimB    = nodeVisualRadius( e.b );
			float chordLen = glm::length( pB - pA );
			if ( chordLen <= trimA + trimB + 1e-4f ) continue;

			glm::vec3 chordDir = ( pB - pA ) / chordLen;
			glm::vec3 q0	   = pA + chordDir * trimA;
			glm::vec3 q1	   = pB - chordDir * trimB;

			bool hi		  = ( e.a == selectedNode || e.b == selectedNode );
			glm::vec3 edgeCol = nodes[ e.b ].color * ( nodes[ e.b ].isDir ? 1.0f : 0.88f );
			glm::vec3 colA	  = hi ? glm::mix( edgeCol, glm::vec3( 1.00f, 0.94f, 1.00f ), 0.55f ) : edgeCol;
			glm::vec3 colB	  = colA;
			float rStart	  = ( hi ? 0.0044f : 0.0028f ) * zoomRatio();
			float rEnd	  = ( hi ? 0.0017f : 0.0011f ) * zoomRatio();

			capsuleScratch.push_back(
			    { glm::vec4( q0, rStart ), glm::vec4( q1, zeroPick ), glm::vec4( colA, rEnd ), glm::vec4( colB, 1.0f ) } );
		}
		constexpr int SHAFT_SEGS      = 10;
		constexpr int HEAD_SEGS	      = 12;
		constexpr float HALF_ARC      = 0.30f;
		constexpr float HEAD_START    = 0.56f; // shaft spans [0, 0.56], sharp arrowhead spans [0.56, 1.0]
		const glm::vec3 axisCols[ 3 ] = { { 0.95f, 0.30f, 0.35f }, { 0.30f, 0.92f, 0.45f }, { 0.32f, 0.58f, 1.00f } };
		for ( int plane = 0; plane < 3; ++plane ) {
			int ringAxis = plane + 1;
			bool act = ( activeGizmo == ringAxis ), hov = ( hoveredGizmo == ringAxis );
			float ringId   = capsuleParam_t::encodePick( GIZMO_PICK_BASE | uint32_t( ringAxis ) );
			float shaftR   = ( act ? 0.0042f : ( hov ? 0.0035f : 0.0028f ) ) * zoomRatio();
			float headBase = ( act ? 0.0155f : ( hov ? 0.0135f : 0.0115f ) ) * zoomRatio();
			float headTip  = 0.00005f;
			glm::vec3 rgb  = axisCols[ plane ] * ( act ? 1.45f : ( hov ? 1.18f : 0.85f ) );
			auto evalPt    = [ & ]( float ang ) -> glm::vec3 {
				   glm::vec3 q = ( plane == 0 )	  ? glm::vec3( 0, std::cos( ang ), std::sin( ang ) )
						 : ( plane == 1 ) ? glm::vec3( std::cos( ang ), 0, std::sin( ang ) )
								  : glm::vec3( std::cos( ang ), std::sin( ang ), 0 );
				   return ( rot * q ) * sphereScale + shift;
			};
			for ( int crossIdx = 0; crossIdx < 2; ++crossIdx ) {
				float centerAng = 1.5707963f * float( crossIdx );
				for ( float dirSign : { -1.0f, 1.0f } ) {
					// Cylindrical shaft from center (u=0) to arrowhead base (u=HEAD_START)
					for ( int s = 0; s < SHAFT_SEGS; ++s ) {
						float u0 = HEAD_START * float( s ) / float( SHAFT_SEGS );
						float u1 = HEAD_START * float( s + 1 ) / float( SHAFT_SEGS );
						capsuleScratch.push_back( { glm::vec4( evalPt( centerAng + dirSign * u0 * HALF_ARC ), shaftR ),
									    glm::vec4( evalPt( centerAng + dirSign * u1 * HALF_ARC ), ringId ),
									    glm::vec4( rgb, shaftR ), glm::vec4( rgb, 1.0f ) } );
					}
					// Sharp conical arrowhead from headBase (u=HEAD_START) to needle point (u=1.0)
					for ( int s = 0; s < HEAD_SEGS; ++s ) {
						float f0 = float( s ) / float( HEAD_SEGS );
						float f1 = float( s + 1 ) / float( HEAD_SEGS );
						float u0 = glm::mix( HEAD_START, 1.0f, f0 );
						float u1 = glm::mix( HEAD_START, 1.0f, f1 );
						float r0 = glm::mix( headBase, headTip, f0 );
						float r1 = glm::mix( headBase, headTip, f1 );
						capsuleScratch.push_back( { glm::vec4( evalPt( centerAng + dirSign * u0 * HALF_ARC ), r0 ),
									    glm::vec4( evalPt( centerAng + dirSign * u1 * HALF_ARC ), ringId ),
									    glm::vec4( rgb, r1 ), glm::vec4( rgb, 1.0f ) } );
					}
				}
			}
		}
		const glm::vec3 cardPoles[ 3 ] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
		for ( int a = 0; a < 3; ++a ) {
			glm::vec3 polePos = ( rot * cardPoles[ a ] ) * sphereScale + shift;
			sphereScratch.push_back( { glm::vec4( polePos, 0.0115f * zoomRatio() ), glm::vec4( 0.96f, 0.96f, 1.0f, 1.0f ) } );
		}
		spheres.upload( sphereScratch );
		lines.upload( lineScratch );
		capsules.upload( capsuleScratch );
	}

	static bool isKeywordToken( std::string_view tok ) {
		static const std::unordered_set< std::string_view > kw = {
		    "auto",    "break",	  "case",      "catch",	   "class",    "const",	  "constexpr", "continue", "default", "delete",
		    "do",      "else",	  "enum",      "explicit", "extern",   "false",	  "for",       "friend",   "goto",    "if",
		    "inline",  "mutable", "namespace", "new",	   "noexcept", "nullptr", "operator",  "override", "private", "protected",
		    "public",  "return",  "sizeof",    "static",   "struct",   "switch",  "template",  "this",	   "throw",   "true",
		    "try",     "typedef", "typename",  "union",	   "using",    "virtual", "volatile",  "while",	   "in",      "out",
		    "uniform", "layout",  "flat",      "discard",  "def",      "import",  "from",      "function", "param",   "foreach" };
		return kw.contains( tok );
	}

	static bool isTypeToken( std::string_view tok ) {
		static const std::unordered_set< std::string_view > ty = {
		    "void",	   "bool",    "char",	  "short",    "int",	  "long",   "float",   "double",    "signed",  "unsigned",
		    "size_t",	   "uint8_t", "uint16_t", "uint32_t", "uint64_t", "int8_t", "int16_t", "int32_t",   "int64_t", "string",
		    "string_view", "vector",  "array",	  "span",     "vec2",	  "vec3",   "vec4",    "ivec2",	    "ivec3",   "ivec4",
		    "uvec2",	   "uvec3",   "mat2",	  "mat3",     "mat4",	  "quat",   "uint",    "texture2D", "sampler", "image2D" };
		return ty.contains( tok ) || ( tok.size() > 2 && ( tok.ends_with( "_t" ) || tok.ends_with( "_e" ) ) );
	}
	std::vector< glm::ivec3 > highlightLine( std::string_view line, bool& inBlockComment ) const {
		std::vector< glm::ivec3 > cols( line.size(), theme.text );
		size_t i = 0, n = line.size();
		while ( i < n && ( line[ i ] == ' ' || line[ i ] == '\t' ) )
			++i;
		if ( !inBlockComment && i < n && line[ i ] == '#' ) {
			std::fill( cols.begin() + i, cols.end(), theme.preproc );
			return cols;
		}
		while ( i < n ) {
			if ( inBlockComment ) {
				size_t end = line.find( "*/", i );
				if ( end == std::string_view::npos ) {
					std::fill( cols.begin() + i, cols.end(), theme.comment );
					return cols;
				}
				std::fill( cols.begin() + i, cols.begin() + end + 2, theme.comment );
				inBlockComment = false;
				i	       = end + 2;
				continue;
			}
			if ( i + 1 < n && line[ i ] == '/' && line[ i + 1 ] == '/' ) {
				std::fill( cols.begin() + i, cols.end(), theme.comment );
				return cols;
			}
			if ( i + 1 < n && line[ i ] == '/' && line[ i + 1 ] == '*' ) {
				inBlockComment = true;
				cols[ i ] = cols[ i + 1 ] = theme.comment;
				i += 2;
				continue;
			}
			if ( line[ i ] == '"' || line[ i ] == '\'' ) {
				char q	     = line[ i ];
				size_t start = i++;
				while ( i < n ) {
					if ( line[ i ] == '\\' && i + 1 < n ) {
						i += 2;
						continue;
					}
					if ( line[ i ] == q ) {
						++i;
						break;
					}
					++i;
				}
				std::fill( cols.begin() + start, cols.begin() + i, theme.str );
				continue;
			}
			unsigned char uc = static_cast< unsigned char >( line[ i ] );
			if ( std::isdigit( uc ) && ( i == 0 || !std::isalnum( static_cast< unsigned char >( line[ i - 1 ] ) ) ) ) {
				size_t start = i;
				while ( i < n && ( std::isalnum( static_cast< unsigned char >( line[ i ] ) ) || line[ i ] == '.' ) )
					++i;
				std::fill( cols.begin() + start, cols.begin() + i, theme.number );
				continue;
			}
			if ( std::isalpha( uc ) || uc == '_' ) {
				size_t start = i;
				while ( i < n && ( std::isalnum( static_cast< unsigned char >( line[ i ] ) ) || line[ i ] == '_' ) )
					++i;
				std::string_view tok = line.substr( start, i - start );
				if ( isKeywordToken( tok ) )
					std::fill( cols.begin() + start, cols.begin() + i, theme.keyword );
				else if ( isTypeToken( tok ) )
					std::fill( cols.begin() + start, cols.begin() + i, theme.type );
				continue;
			}
			++i;
		}
		return cols;
	}

	static std::string formatBytes( uint64_t b ) {
		if ( b < 1024u ) return fmt::format( "{} B", b );
		if ( b < 1024u * 1024u ) return fmt::format( "{:.2f} KB ({} B)", double( b ) / 1024.0, b );
		return fmt::format( "{:.2f} MB ({} B)", double( b ) / ( 1024.0 * 1024.0 ), b );
	}

	static glm::vec2 evalDofJitter( uint32_t seed, float z, float ar, float w, float h, float aperture, float focusZ ) {
		if ( aperture <= 1e-6f ) return glm::vec2( 0.0f );
		auto hash2 = []( uint32_t s ) -> glm::vec2 {
			s = ( s ^ 61u ) ^ ( s >> 16u );
			s *= 9u;
			s = s ^ ( s >> 4u );
			s *= 0x27d4eb2du;
			s	    = s ^ ( s >> 15u );
			uint32_t s2 = s * 747796405u + 2891336453u;
			return glm::vec2( float( s ) / 4294967296.0f, float( s2 ) / 4294967296.0f );
		};
		glm::vec2 u1   = hash2( seed ^ 0x9E3779B9u );
		glm::vec2 u2   = hash2( seed ^ 0x85EBCA6Bu );
		float r	       = std::sqrt( u1.x );
		float a	       = 6.2831853f * u1.y;
		glm::vec2 lens = glm::vec2( r * std::cos( a ), r * std::sin( a ) );
		glm::vec2 aa   = ( u2 - 0.5f ) / glm::vec2( std::max( 1.0f, w ), std::max( 1.0f, h ) );
		float coc      = ( z - focusZ ) * aperture;
		return glm::vec2( ( lens.x * coc ) / ar, lens.y * coc ) + aa;
	}

	void drawGraphLabels( textRenderer_t& text, uint32_t dofSeed = 0u, float dofAperture = 0.0f, float dofFocusZ = 0.0f ) {
		auto* cardBg	   = text.getLayer( "walrusLabelBg" );
		auto* tiny	   = text.getLayer( "walrusLabel" );
		glm::vec2 layerJit = evalDofJitter( dofSeed * 747796405u + 2891336453u, 0.25f,
						    float( std::max( 1u, text.screenSize.width ) ) / float( std::max( 1u, text.screenSize.height ) ),
						    float( std::max( 1u, text.screenSize.width ) ), float( std::max( 1u, text.screenSize.height ) ),
						    dofAperture * 0.45f, dofFocusZ );
		glm::ivec2 pxOff{ int( std::round( layerJit.x * 0.5f * float( text.screenSize.width ) ) ),
				  int( std::round( layerJit.y * 0.5f * float( text.screenSize.height ) ) ) };
		if ( cardBg ) {
			cardBg->offsetPx = pxOff;
			cardBg->clear();
		}
		if ( tiny ) tiny->offsetPx = pxOff;
		labelHitRects.clear();
		if ( tiny ) {
			tiny->clear();
			glm::mat3 rot = glm::mat3_cast( orientation );
			glm::vec3 shift( sphereOffsetX, 0.0f, 0.0f );
			lastScreenW = std::max( 1u, text.screenSize.width );
			lastScreenH = std::max( 1u, text.screenSize.height );
			float ar    = float( lastScreenW ) / float( lastScreenH );

			for ( auto& nd : nodes )
				nd.labelTarget = false;

			struct labelCand_t {
				size_t idx;
				float priority;
				float screenR;
				glm::vec3 p;
			};
			std::vector< labelCand_t > cands;
			cands.reserve( nodes.size() );

			for ( size_t i = 0; i < nodes.size(); ++i ) {
				glm::vec3 h = mobiusAdd( -focus, nodes[ i ].pos );
				float r2 = glm::dot( h, h ), mag = std::max( 0.08f, 1.0f - r2 );
				if ( mag < 0.14f ) continue;
				glm::vec3 p   = ( rot * h ) * sphereScale + shift;
				float s	      = 1.0f / std::max( 0.45f, 1.35f + p.z * 0.55f );
				float baseR   = ( nodes[ i ].isDir ? 0.038f : nodes[ i ].baseRadius ) * nodeScale * zoomRatio() * mag;
				float screenR = baseR * s;
				bool sel = ( int( i ) == selectedNode ), hov = ( int( i ) == hoveredNode );

				if ( !sel && !hov ) {
					if ( nodes[ i ].isDir && screenR < 0.0085f ) continue;
					if ( !nodes[ i ].isDir && screenR < 0.0120f ) continue;
				}
				float prio = ( sel ? 1000.0f : 0.0f ) + ( hov ? 500.0f : 0.0f ) + ( nodes[ i ].isDir ? 10.0f : 0.0f ) +
					     nodes[ i ].labelAlpha * 2.5f + screenR * 100.0f - p.z;
				cands.push_back( { i, prio, screenR, p } );
			}

			std::sort( cands.begin(), cands.end(), []( const labelCand_t& a, const labelCand_t& b ) { return a.priority > b.priority; } );

			struct rect_t {
				int x0, y0, x1, y1;
			};
			std::vector< rect_t > placed;
			placed.reserve( cands.size() );

			for ( const auto& c : cands ) {
				size_t i   = c.idx;
				float s	   = 1.0f / std::max( 0.45f, 1.35f + c.p.z * 0.55f );
				float ndcX = c.p.x * s / ar;
				float ndcY = c.p.y * s + c.screenR * 1.32f;
				if ( ndcX < -1.04f || ndcX > 0.16f || ndcY < -0.96f || ndcY > 0.96f ) continue;

				int len = int( nodes[ i ].name.size() );
				int cx	= int( ( ndcX * 0.5f + 0.5f ) * float( tiny->cols ) ) - len / 2;
				int cy	= int( ( ndcY * 0.5f + 0.5f ) * float( tiny->rows ) );
				if ( cx < 0 || cy < 0 || uint32_t( cy ) >= tiny->rows ) continue;

				rect_t box{ cx - 1, cy, cx + len + 1, cy };
				bool overlaps = false;
				for ( const auto& r : placed ) {
					if ( box.x0 <= r.x1 && box.x1 >= r.x0 && box.y0 <= r.y1 && box.y1 >= r.y0 ) {
						overlaps = true;
						break;
					}
				}
				if ( overlaps ) continue;
				placed.push_back( box );
				nodes[ i ].labelTarget = true;
			}

			float fadeRate				  = 1.0f - std::exp( -10.5f * lastDt );
			static constexpr uint8_t bayer4[ 4 ][ 4 ] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

			for ( size_t i = 0; i < nodes.size(); ++i ) {
				float tgt = nodes[ i ].labelTarget ? 1.0f : 0.0f;
				nodes[ i ].labelAlpha += ( tgt - nodes[ i ].labelAlpha ) * fadeRate;
				if ( nodes[ i ].labelAlpha < 0.03f ) {
					nodes[ i ].labelAlpha = 0.0f;
					continue;
				}
				glm::vec3 h = mobiusAdd( -focus, nodes[ i ].pos );
				float r2 = glm::dot( h, h ), mag = std::max( 0.08f, 1.0f - r2 );
				glm::vec3 p = ( rot * h ) * sphereScale + shift;
				float s	    = 1.0f / std::max( 0.45f, 1.35f + p.z * 0.55f );
				float baseR = ( nodes[ i ].isDir ? 0.038f : nodes[ i ].baseRadius ) * nodeScale * zoomRatio() * mag;
				float ndcX  = p.x * s / ar;
				float ndcY  = p.y * s + ( baseR * s ) * 1.32f;
				if ( ndcX < -1.04f || ndcX > 0.16f || ndcY < -0.96f || ndcY > 0.96f ) continue;

				int len = int( nodes[ i ].name.size() );
				int cx	= int( ( ndcX * 0.5f + 0.5f ) * float( tiny->cols ) ) - len / 2;
				int cy	= int( ( ndcY * 0.5f + 0.5f ) * float( tiny->rows ) );
				if ( cx < 0 || cy < 0 || uint32_t( cy ) >= tiny->rows ) continue;

				float a	 = nodes[ i ].labelAlpha;
				bool sel = ( int( i ) == selectedNode ), hov = ( int( i ) == hoveredNode );
				float zShade	   = std::clamp( std::pow( std::clamp( 1.0f - p.z * 0.65f, 0.25f, 1.2f ), 1.25f ), 0.30f, 1.15f );
				glm::ivec3 baseCol = nodes[ i ].isDir ? glm::ivec3{ 168, 168, 176 } : uiColorForExt( nodes[ i ].ext );
				glm::vec3 litCol =
				    sel ? glm::mix( glm::vec3( baseCol ), glm::vec3( 255.0f ), 0.28f )
					: ( hov ? glm::mix( glm::vec3( baseCol ), glm::vec3( 255.0f ), 0.18f ) : glm::vec3( baseCol ) * zShade );
				glm::vec3 fadedCol = litCol * a;

				if ( cardBg && uint32_t( cy ) < cardBg->rows ) {
					int bx0	    = std::max( 0, cx - 1 );
					int bx1	    = std::min< int >( int( cardBg->cols ) - 1, cx + len );
					uint32_t py = uint32_t( cy );
					for ( int bx = bx0; bx <= bx1; ++bx ) {
						uint32_t px  = uint32_t( bx );
						float thresh = ( float( bayer4[ py & 3u ][ px & 3u ] ) + 0.5f ) / 16.0f;
						if ( a >= 0.72f || ( a / 0.72f ) > thresh ) {
							cardBg->writeCChar( { px, py }, cChar_t( { 0, 0, 0 }, cp437::FILL_100 ) );
						}
					}
				}

				labelHitRects.push_back( { std::max( 0, cx - 1 ), cy, cx + len, cy, int( i ) } );
				for ( int k = 0; k < len; ++k ) {
					uint32_t px = uint32_t( cx + k );
					uint32_t py = uint32_t( cy );
					if ( px >= tiny->cols ) break;
					float thresh = ( float( bayer4[ py & 3u ][ px & 3u ] ) + 0.5f ) / 16.0f;
					if ( a >= 0.72f || ( a / 0.72f ) > thresh ) {
						tiny->writeChar( { px, py }, uint8_t( nodes[ i ].name[ k ] ), glm::ivec3( fadedCol ) );
					}
				}
			}
		}
	}

	void drawOverlayHUD( textRenderer_t& text ) {
		auto *bg = text.getLayer( "termBg" ), *fg = text.getLayer( "termFg" ), *hi = text.getLayer( "termHi" );
		auto* body = text.getLayer( "termBody" ) ? text.getLayer( "termBody" ) : fg;
		if ( !active || !fg || !hi || fg->cols < 60 || fg->rows < 16 ) return;
		uint32_t x0 = uint32_t( float( fg->cols ) * 0.60f ), x1 = fg->cols - 2, y0 = 2, y1 = fg->rows - 3;
		if ( x1 <= x0 + 20 || y1 <= y0 + 10 ) return;
		uint32_t innerW = x1 - x0 - 1;
		if ( bg ) bg->drawRectConstant( { x0, y0 }, { x1, y1 }, cChar_t( theme.bg, cp437::FILL_100 ) );
		fg->drawBox( { x0, y0 }, { x1, y1 }, theme.border, true );
		hi->writeString( { x0 + 2, y0 }, fmt::format( " WALRUS // NODE INSPECTOR ({} nodes) ", nodes.size() ).substr( 0, innerW ),
				 theme.header );
		if ( selectedNode < 0 || selectedNode >= int( nodes.size() ) ) {
			hi->writeString( { x0 + 2, y0 + 2 }, "No node selected.", theme.header );
			body->writeString( { x0 + 2, y0 + 4 }, "Left-click a node on the left sphere to inspect.", theme.meta );
			return;
		}
		const auto& n = nodes[ selectedNode ];
		uint32_t valW = ( innerW > 13 ) ? ( innerW - 13 ) : 1;
		fg->writeString( { x0 + 2, y0 + 1 }, "Path      :", theme.meta );
		hi->writeString( { x0 + 14, y0 + 1 }, n.relPath.substr( 0, valW ), theme.header );
		fg->writeString( { x0 + 2, y0 + 2 }, "Extension :", theme.meta );
		body->writeString( { x0 + 14, y0 + 2 }, ( n.isDir ? "<directory>" : ( n.ext.empty() ? "<none>" : n.ext ) ).substr( 0, valW ),
				   n.isDir ? theme.preproc : uiColorForExt( n.ext ) );
		fg->writeString( { x0 + 2, y0 + 3 }, "Disk Size :", theme.meta );
		body->writeString( { x0 + 14, y0 + 3 },
				   ( n.isDir ? fmt::format( "{} children", n.children.size() ) : formatBytes( n.sizeBytes ) ).substr( 0, valW ),
				   theme.number );
		fg->writeString( { x0 + 2, y0 + 4 }, "Lines     :", theme.meta );
		body->writeString( { x0 + 14, y0 + 4 }, ( n.isDir ? "-" : fmt::format( "{}", n.lineCount ) ).substr( 0, valW ), theme.str );
		uint32_t sepY = y0 + 5;
		fg->writeChar( { x0, sepY }, 204, theme.border );
		fg->writeChar( { x1, sepY }, 185, theme.border );
		for ( uint32_t x = x0 + 1; x < x1; ++x )
			fg->writeChar( { x, sepY }, cp437::HORIZONTAL_DOUBLE, theme.border );
		uint32_t codeY0 = sepY + 1, codeY1 = y1 - 1;
		if ( codeY1 <= codeY0 ) return;
		lastViewH = codeY1 - codeY0 + 1;
		if ( n.isDir ) {
			uint64_t subFiles = 0, subDirs = 0, subBytes = 0, subLines = 0;
			int directFiles = 0, directDirs = 0;
			for ( int c : n.children ) {
				if ( nodes[ c ].isDir )
					directDirs++;
				else
					directFiles++;
			}
			struct extStat_t {
				std::string ext;
				uint64_t files = 0, lines = 0, bytes = 0;
			};
			std::vector< extStat_t > extStats;
			auto gather = [ & ]( auto& self, int idx ) -> void {
				for ( int c : nodes[ idx ].children ) {
					if ( nodes[ c ].isDir ) {
						subDirs++;
						self( self, c );
					} else {
						subFiles++;
						subBytes += nodes[ c ].sizeBytes;
						subLines += nodes[ c ].lineCount;
						std::string ex = nodes[ c ].ext.empty() ? "<none>" : nodes[ c ].ext;
						auto it	       = std::find_if( extStats.begin(), extStats.end(),
									       [ & ]( const extStat_t& s ) { return s.ext == ex; } );
						if ( it == extStats.end() )
							extStats.push_back( { ex, 1, nodes[ c ].lineCount, nodes[ c ].sizeBytes } );
						else {
							it->files++;
							it->lines += nodes[ c ].lineCount;
							it->bytes += nodes[ c ].sizeBytes;
						}
					}
				}
			};
			gather( gather, selectedNode );
			std::sort( extStats.begin(), extStats.end(), []( const extStat_t& a, const extStat_t& b ) {
				return ( a.lines != b.lines ) ? ( a.lines > b.lines ) : ( a.bytes > b.bytes );
			} );

			uint32_t py = codeY0;
			auto putRow = [ & ]( const std::string& k, const std::string& v, glm::ivec3 vc ) {
				if ( py > codeY1 ) return;
				fg->writeString( { x0 + 2, py }, k, theme.meta );
				body->writeString( { x0 + 18, py }, v.substr( 0, innerW > 19 ? innerW - 19 : 1 ), vc );
				py++;
			};
			hi->writeString( { x0 + 2, py++ }, "FOLDER SUMMARY (RECURSIVE)", theme.header );
			putRow( "Direct Items  :", fmt::format( "{} folders, {} files", directDirs, directFiles ), theme.text );
			putRow( "Subtree Total :", fmt::format( "{} folders, {} files", subDirs, subFiles ), theme.type );
			putRow( "Total Size    :", formatBytes( subBytes ), theme.number );
			putRow( "Total Lines   :", fmt::format( "{} lines", subLines ), theme.str );
			py++;
			if ( py <= codeY1 && !extStats.empty() ) {
				hi->writeString( { x0 + 2, py++ }, "BY FILE EXTENSION", theme.header );
				for ( const auto& es : extStats ) {
					if ( py > codeY1 ) break;
					double pct	= ( subLines > 0 ) ? ( 100.0 * double( es.lines ) / double( subLines ) )
									   : ( subBytes > 0 ? 100.0 * double( es.bytes ) / double( subBytes ) : 0.0 );
					std::string row = fmt::format( "{:<8} {:>3} files | {:>6} lines ({:>4.1f}%) | {}", es.ext, es.files, es.lines,
								       pct, formatBytes( es.bytes ) );
					body->writeString( { x0 + 2, py++ }, row.substr( 0, innerW - 2 ), uiColorForExt( es.ext ) );
				}
				py++;
			}
			if ( py <= codeY1 && !n.children.empty() ) {
				hi->writeString( { x0 + 2, py++ }, "DIRECT CONTENTS", theme.header );
				for ( int c : n.children ) {
					if ( py > codeY1 ) break;
					const auto& ch	  = nodes[ c ];
					std::string label = ch.isDir ? ( ch.name + "/" ) : ch.name;
					std::string info  = ch.isDir ? fmt::format( "{} items", ch.children.size() )
								     : fmt::format( "{} ln | {}", ch.lineCount, formatBytes( ch.sizeBytes ) );
					std::string row	  = fmt::format( "{:<28} {}", label.substr( 0, 28 ), info );
					body->writeString( { x0 + 2, py++ }, row.substr( 0, innerW - 2 ),
							   ch.isDir ? theme.preproc : uiColorForExt( ch.ext ) );
				}
			}
			return;
		}
		if ( cachedLines.empty() ) {
			body->writeString( { x0 + 2, codeY0 + 1 }, "[Binary or empty file]", theme.meta );
			return;
		}
		int digits	 = std::max( 3, int( std::to_string( cachedLines.size() ).size() ) );
		uint32_t gutterW = uint32_t( digits + 3 );
		lastViewW	 = ( innerW > gutterW ) ? ( innerW - gutterW ) : 1;
		clampScroll();
		bool inBlock = false;
		for ( int pre = 0; pre < scrollY && pre < int( cachedLines.size() ); ++pre ) {
			size_t pos = 0;
			while ( pos < cachedLines[ pre ].size() ) {
				if ( !inBlock ) {
					size_t o = cachedLines[ pre ].find( "/*", pos );
					if ( o == std::string::npos ) break;
					inBlock = true;
					pos	= o + 2;
				} else {
					size_t c = cachedLines[ pre ].find( "*/", pos );
					if ( c == std::string::npos ) break;
					inBlock = false;
					pos	= c + 2;
				}
			}
		}
		for ( uint32_t row = 0; row < lastViewH; ++row ) {
			int lineIdx = scrollY + int( row );
			if ( lineIdx >= int( cachedLines.size() ) ) break;
			uint32_t py	   = codeY0 + row;
			std::string numStr = fmt::format( "{:>{}} ", lineIdx + 1, digits );
			fg->writeString( { x0 + 1, py }, numStr, theme.lineNum );
			fg->writeChar( { x0 + 1 + uint32_t( numStr.size() ), py }, cp437::VERTICAL_SINGLE, theme.lineNum );
			const std::string& ln = cachedLines[ lineIdx ];
			auto cols	      = highlightLine( ln, inBlock );
			std::string displayLn = ln;

			if ( n.ext == ".yaml" || n.ext == ".yml" ) {
				size_t colon  = ln.find( ':' );
				size_t openP  = ( colon != std::string::npos ) ? ln.find( '(', colon ) : std::string::npos;
				size_t closeP = ( openP != std::string::npos ) ? ln.find( ')', openP ) : std::string::npos;
				if ( closeP != std::string::npos ) {
					std::string inner = ln.substr( openP + 1, closeP - openP - 1 );
					for ( char& ch : inner )
						if ( ch == ',' ) ch = ' ';
					int r = -1, g = -1, b = -1;
					char extra = 0;
					if ( std::sscanf( inner.c_str(), " %d %d %d %c", &r, &g, &b, &extra ) == 3 && r >= 0 && r <= 255 && g >= 0 &&
					     g <= 255 && b >= 0 && b <= 255 ) {
						glm::ivec3 swatchCol{ r, g, b };
						std::fill( cols.begin() + openP, cols.begin() + closeP + 1, swatchCol );
						std::string swatch = { ' ', char( cp437::FILL_100 ), char( cp437::FILL_100 ) };
						displayLn.insert( closeP + 1, swatch );
						cols.insert( cols.begin() + closeP + 1, { theme.text, swatchCol, swatchCol } );
					}
				}
			}

			uint32_t codeX0 = x0 + 1 + gutterW;
			for ( uint32_t c = 0; c < lastViewW; ++c ) {
				size_t srcIdx = size_t( scrollX ) + size_t( c );
				if ( srcIdx >= displayLn.size() ) break;
				body->writeCChar( { codeX0 + c, py }, cChar_t( cols[ srcIdx ], uint8_t( displayLn[ srcIdx ] ) ) );
			}
		}
		std::string footer = fmt::format( " Ln {}/{}  Col {}  [Wheel: V | Shift+Wheel: H] ", scrollY + 1, cachedLines.size(), scrollX + 1 );
		if ( innerW > footer.size() + 2 ) hi->writeString( { x1 - uint32_t( footer.size() ) - 1, y1 }, footer, theme.meta );
	}
};
#endif
