// =============================================================================
// lens.h - Optical Lens System, Outline Generator & GPU Interface Packing
// =============================================================================
#ifndef LENS_H
#define LENS_H

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <glm/glm.hpp>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

static constexpr float LENS_INF = std::numeric_limits< float >::max();
static constexpr uint32_t MAX_LENS_INTERFACES = 32u;

// clang-format off
enum lensInterfaceCode_e : int32_t { 
	LENS_CODE_APERTURE = 0b00,
	LENS_CODE_AIR_TO_GLASS = 0b01,
	LENS_CODE_GLASS_TO_AIR = 0b10,
	LENS_CODE_CEMENTED = 0b11
};
// clang-format on

struct interfaceDescription_t {
	float radius = LENS_INF;
	float thickness = 0.0f;
	float semiAperture = 0.0f;
	bool isAir = true;
	float index = 1.0003f;
	float abbeNumber = 89.3f;
	std::string glassType;

	interfaceDescription_t() = default;
	interfaceDescription_t( float radiusIn, float thicknessIn, float semiApertureIn ) : radius( radiusIn ), thickness( thicknessIn ), semiAperture( semiApertureIn ), isAir( true ) {}
	interfaceDescription_t( float radiusIn, float thicknessIn, float semiApertureIn, float indexIn, float abbeIn, std::string glassTypeIn = "" ) : radius( radiusIn ), thickness( thicknessIn ), semiAperture( semiApertureIn ), isAir( false ), index( indexIn ), abbeNumber( abbeIn ), glassType( std::move( glassTypeIn ) ) {}

	glm::vec2 cauchyCoefficients() const {
		if ( isAir || abbeNumber <= 1e-4f ) return { 1.0003f, 0.0f };
		constexpr float invLambdaF2 = 1.0f / ( 0.48613f * 0.48613f );
		constexpr float invLambdaC2 = 1.0f / ( 0.65627f * 0.65627f );
		constexpr float invLambdaD2 = 1.0f / ( 0.58756f * 0.58756f );
		const float cauchyB = ( index - 1.0f ) / ( abbeNumber * ( invLambdaF2 - invLambdaC2 ) );
		const float cauchyA = index - cauchyB * invLambdaD2;
		return { cauchyA, cauchyB };
	}
};

struct alignas( 16 ) gpuInterfaceDescription_t {
	float radius = 0.0f;
	float axisPos = 0.0f;
	float semiAperture = 0.0f;
	float cosTerm = 0.0f;
	float frontCauchyA = 1.0f;
	float frontCauchyB = 0.0f;
	float backCauchyA = 1.0f;
	float backCauchyB = 0.0f;
	int32_t interfaceCode = 0;
	int32_t pad0 = 0;
	int32_t pad1 = 0;
	int32_t pad2 = 0;
};

struct alignas( 16 ) gpuLensDescription_t {
	glm::vec2 mouseLoc = glm::vec2( 0.5f );
	int32_t mouseReset = 1;
	int32_t framesSinceReset = 0;
	float testPatternDistance = 10.0f;
	float testPatternScaling = 1.0f;
	float rearElementSA = 0.0f;
	float rearElementZ = 0.0f;
	float totalSystemThickness = 0.0f;
	float numElements = 0.0f;
	glm::vec2 filmSize = glm::vec2( 36.0f, 24.0f );
	float maxSemiAperture = 0.0f;
	float apertureAdjust = 1.0f;
	float focusAdjust = 0.0f;
	float pad0 = 0.0f;
	gpuInterfaceDescription_t interfaces[ MAX_LENS_INTERFACES ]{};
};

struct lensGroupInfo_t {
	int groupIndex = 0;
	int firstInterface = 0;
	int lastInterface = 0;
	float startZ = 0.0f;
	float endZ = 0.0f;
	float efl = 0.0f;
	float power = 0.0f; // 1.0f / efl (mm^-1)
	bool valid = false;
};

struct alignas( 16 ) gpuGroupDescription_t {
	float startZ = 0.0f;
	float endZ = 0.0f;
	float power = 0.0f;
	int groupIdx = 0;
};

struct lensOutlineSeg_t {
	glm::vec2 p0{ 0.0f };
	glm::vec2 p1{ 0.0f };
	int32_t tag = 0;
};

struct lens_t {
	std::string name;
	std::string source;
	std::vector< interfaceDescription_t > interfaces;
	glm::vec2 filmSize = glm::vec2( 36.0f, 24.0f );
	float apertureAdjust = 1.0f;
	float focusAdjust = 0.0f;

	void clear() { interfaces.clear(); }
	void addAir( float radius, float thickness, float semiAperture ) { interfaces.emplace_back( radius, thickness, semiAperture ); }
	void addElement( float radius, float thickness, float semiAperture, float index, float abbeNumber, std::string glassType = "" ) { interfaces.emplace_back( radius, thickness, semiAperture, index, abbeNumber, std::move( glassType ) ); }

	std::vector< uint8_t > computeOccupancyCodes() const {
		std::vector< uint8_t > codes;
		codes.reserve( interfaces.size() );
		bool prevAir = true;
		for ( const auto& itf : interfaces ) {
			codes.push_back( uint8_t( ( prevAir ? 0 : 2 ) + ( itf.isAir ? 0 : 1 ) ) );
			prevAir = itf.isAir;
		}
		return codes;
	}

	static glm::vec2 rimPoint( float axisPos, float radius, float semiAp ) {
		if ( std::abs( radius ) >= LENS_INF * 0.5f ) return { axisPos, semiAp };
		const float sa = std::min( semiAp, std::abs( radius ) * 0.999f );
		const glm::vec2 ctr = { axisPos + radius, 0.0f };
		const float arcAngle = std::asin( sa / std::abs( radius ) );
		glm::vec2 pt = ctr - glm::vec2( std::cos( arcAngle ), std::sin( arcAngle ) ) * radius;
		if ( radius < 0.0f ) pt.y = -pt.y;
		return pt;
	}

	std::vector< lensOutlineSeg_t > buildOutlineSegments() const {
		std::vector< lensOutlineSeg_t > segs;
		if ( interfaces.empty() ) return segs;
		const std::vector< uint8_t > codes = computeOccupancyCodes();
		float maxSA = 0.0f, totalThick = 0.0f;
		for ( const auto& itf : interfaces ) {
			maxSA = std::max( maxSA, itf.semiAperture );
			totalThick += itf.thickness;
		}
		float axisPos = 0.0f;
		for ( size_t i = 0; i < interfaces.size(); ++i ) {
			const float sa = interfaces[ i ].semiAperture, r = interfaces[ i ].radius, t = interfaces[ i ].thickness;
			const int32_t tag = int32_t( i );
			if ( codes[ i ] == LENS_CODE_APERTURE ) {
				const float outerY = sa + 0.33f * std::max( 1.0f, maxSA );
				segs.push_back( { { axisPos, -outerY }, { axisPos, -sa }, tag } );
				segs.push_back( { { axisPos, outerY }, { axisPos, sa }, tag } );
			} else if ( std::abs( r ) >= LENS_INF * 0.5f ) {
				segs.push_back( { { axisPos, -sa }, { axisPos, sa }, tag } );
			} else {
				const glm::vec2 ctr = { axisPos + r, 0.0f };
				const float arcAngle = std::asin( std::min( sa, std::abs( r ) * 0.999f ) / std::abs( r ) );
				const int steps = std::max( 12, int( std::ceil( arcAngle * 48.0f ) ) );
				for ( int s = 0; s < steps; ++s ) {
					const float k0 = arcAngle * float( s ) / float( steps );
					const float k1 = arcAngle * float( s + 1 ) / float( steps );
					glm::vec2 p1 = ctr - glm::vec2( std::cos( k0 ), std::sin( k0 ) ) * r;
					glm::vec2 p2 = ctr - glm::vec2( std::cos( k1 ), std::sin( k1 ) ) * r;
					if ( std::abs( p2.y ) > sa ) p2.y *= sa / std::abs( p2.y );
					segs.push_back( { p1, p2, tag } );
					segs.push_back( { { p1.x, -p1.y }, { p2.x, -p2.y }, tag } );
				}
			}
			if ( ( codes[ i ] == LENS_CODE_AIR_TO_GLASS || codes[ i ] == LENS_CODE_CEMENTED ) && ( i + 1 < interfaces.size() ) ) {
				glm::vec2 p1 = rimPoint( axisPos, r, sa );
				glm::vec2 p2 = rimPoint( axisPos + t, interfaces[ i + 1 ].radius, interfaces[ i + 1 ].semiAperture );
				if ( std::abs( p1.y - p2.y ) < 0.001f ) {
					segs.push_back( { p1, p2, -1 } );
					segs.push_back( { { p1.x, -p1.y }, { p2.x, -p2.y }, -1 } );
				} else if ( p1.y > p2.y ) {
					const float dy = p2.y - p1.y, dx = p2.x - p1.x;
					segs.push_back( { p1, p1 + glm::vec2( dx, 0.0f ), -1 } );
					segs.push_back( { p2, p2 - glm::vec2( 0.0f, dy ), -1 } );
					segs.push_back( { { p1.x, -p1.y }, { p1.x, -p1.y - dy }, -1 } );
					segs.push_back( { { p2.x, -p2.y }, { p2.x - dx, -p2.y }, -1 } );
				} else {
					const float dy = p2.y - p1.y, dx = p2.x - p1.x;
					segs.push_back( { p1, p1 + glm::vec2( dx, 0.0f ), -1 } );
					segs.push_back( { p2, p2 - glm::vec2( 0.0f, dy ), -1 } );
					segs.push_back( { { p1.x, -p1.y }, { p1.x + dx, -p1.y }, -1 } );
					segs.push_back( { { p2.x, -p2.y }, { p2.x, -p2.y + dy }, -1 } );
				}
			}
			axisPos += t;
		}
		const float filmX = totalThick + focusAdjust, filmHalfH = std::max( 4.0f, filmSize.y * 0.5f ), capHalfW = std::max( 1.5f, totalThick * 0.025f );
		segs.push_back( { { filmX, -filmHalfH }, { filmX, filmHalfH }, -2 } );
		segs.push_back( { { filmX - capHalfW, filmHalfH }, { filmX + capHalfW, filmHalfH }, -2 } );
		segs.push_back( { { filmX - capHalfW, -filmHalfH }, { filmX + capHalfW, -filmHalfH }, -2 } );
		return segs;
	}

	std::vector< lensGroupInfo_t > computeGroups( float wavelengthUm = 0.58756f ) const {
		std::vector< lensGroupInfo_t > groups;
		if ( interfaces.empty() ) return ( groups );

		auto evalIndex = [ & ]( const interfaceDescription_t& itf ) -> float {
			if ( itf.isAir ) return ( 1.0003f );
			const glm::vec2 ab = itf.cauchyCoefficients();
			return ( ab.x + ab.y / ( wavelengthUm * wavelengthUm ) );
		};

		float zCursor = 0.0f;
		std::vector< float > zPositions( interfaces.size(), 0.0f );
		for ( size_t i = 0; i < interfaces.size(); ++i ) {
			zPositions[ i ] = zCursor;
			zCursor += interfaces[ i ].thickness;
		}

		int idx = 0;
		const int count = int( interfaces.size() );
		while ( idx < count ) {
			if ( interfaces[ idx ].isAir ) {
				++idx;
				continue;
			}
			int startIdx = idx;
			while ( idx < count && !interfaces[ idx ].isAir ) {
				++idx;
			}
			int endIdx = idx - 1;

			lensGroupInfo_t grp{};
			grp.groupIndex = int( groups.size() );
			grp.firstInterface = startIdx;
			grp.lastInterface = endIdx;
			grp.startZ = zPositions[ startIdx ];
			grp.endZ = ( endIdx + 1 < count ) ? zPositions[ endIdx + 1 ] : zCursor;

			// Paraxial ABCD matrix across this isolated air-to-air group
			glm::mat2 mat( 1.0f );
			float prevN = 1.0003f;
			for ( int k = startIdx; k <= endIdx; ++k ) {
				const auto& itf = interfaces[ k ];
				const float nextN = evalIndex( itf );
				const bool isPlano = ( std::abs( itf.radius ) >= LENS_INF * 0.5f ) || ( std::abs( itf.radius ) <= 1e-5f );
				const float pTerm = isPlano ? 0.0f : ( ( prevN - nextN ) / ( itf.radius * nextN ) );
				const glm::mat2 ref = glm::mat2( glm::vec2( 1.0f, pTerm ), glm::vec2( 0.0f, prevN / nextN ) );
				mat = ref * mat;

				if ( k < endIdx ) {
					const glm::mat2 tr = glm::mat2( glm::vec2( 1.0f, 0.0f ), glm::vec2( itf.thickness, 1.0f ) );
					mat = tr * mat;
				}
				prevN = nextN;
			}
			// Exit refraction back into air (n = 1.0003) at the trailing surface if endIdx + 1 is air
			if ( endIdx + 1 < count ) {
				const auto& exitItf = interfaces[ endIdx + 1 ];
				const bool isPlano = ( std::abs( exitItf.radius ) >= LENS_INF * 0.5f ) || ( std::abs( exitItf.radius ) <= 1e-5f );
				const float airN = 1.0003f;
				const float pTerm = isPlano ? 0.0f : ( ( prevN - airN ) / ( exitItf.radius * airN ) );
				const glm::mat2 ref = glm::mat2( glm::vec2( 1.0f, pTerm ), glm::vec2( 0.0f, prevN / airN ) );
				mat = ref * mat;
			}

			const float elemC = mat[ 0 ][ 1 ];
			if ( std::abs( elemC ) > 1e-7f ) {
				grp.efl = -1.0f / elemC;
				grp.power = -elemC;
				grp.valid = std::isfinite( grp.efl );
			}
			groups.push_back( grp );
		}
		return ( groups );
	}

	bool saveYaml( const std::filesystem::path& outPath ) const {
		std::error_code ec;
		std::filesystem::create_directories( outPath.parent_path(), ec );
		std::ofstream out( outPath, std::ios::binary );
		if ( !out.is_open() ) return false;
		out << fmt::format( "name: \"{}\"\nsource: \"{}\"\nfilmSize: [{:.5f}, {:.5f}]\ninterfaces:\n", name, source, filmSize.x, filmSize.y );
		for ( size_t i = 0; i < interfaces.size(); ++i ) {
			const auto& itf = interfaces[ i ];
			const std::string radStr = ( std::abs( itf.radius ) >= LENS_INF * 0.5f ) ? "inf" : fmt::format( "{:.5f}", itf.radius );
			out << fmt::format( "  - index: {}\n    radius: {}\n    thickness: {:.5f}\n    semiAperture: {:.5f}\n    isAir: {}\n    ior: "
					    "{:.5f}\n    abbe: {:.5f}\n",
					    i + 1, radStr, itf.thickness, itf.semiAperture, itf.isAir ? "true" : "false", itf.index, itf.abbeNumber );
			if ( !itf.glassType.empty() ) out << fmt::format( "    glassType: \"{}\"\n", itf.glassType );
		}
		return true;
	}

	bool loadYaml( const std::filesystem::path& inPath ) {
		std::ifstream in( inPath );
		if ( !in.is_open() ) return false;
		std::string nextName, nextSource;
		glm::vec2 nextFilm{ 36.0f, 24.0f };
		std::vector< interfaceDescription_t > nextInterfaces;
		interfaceDescription_t cur{};
		bool inList = false, hasItem = false;

		auto trim = []( std::string s ) -> std::string {
			const size_t a = s.find_first_not_of( " \t\r\n" );
			if ( a == std::string::npos ) return {};
			s = s.substr( a, s.find_last_not_of( " \t\r\n" ) - a + 1 );
			if ( s.size() >= 2 && ( ( s.front() == '"' && s.back() == '"' ) || ( s.front() == '\'' && s.back() == '\'' ) ) ) s = s.substr( 1, s.size() - 2 );
			return s;
		};
		auto flushItem = [ & ]() {
			if ( hasItem ) {
				nextInterfaces.push_back( std::move( cur ) );
				cur = {};
				hasItem = false;
			}
		};

		std::string rawLine;
		while ( std::getline( in, rawLine ) ) {
			const size_t hashPos = rawLine.find( '#' );
			if ( hashPos != std::string::npos ) rawLine.erase( hashPos );
			std::string line = trim( rawLine );
			if ( line.empty() ) continue;
			if ( line == "interfaces:" ) {
				inList = true;
				continue;
			}
			if ( line.rfind( "- ", 0 ) == 0 ) {
				flushItem();
				inList = hasItem = true;
				line = trim( line.substr( 2 ) );
			}
			const size_t colon = line.find( ':' );
			if ( colon == std::string::npos ) continue;
			const std::string key = trim( line.substr( 0, colon ) );
			const std::string val = trim( line.substr( colon + 1 ) );
			if ( !inList ) {
				if ( key == "name" )
					nextName = val;
				else if ( key == "source" )
					nextSource = val;
				else if ( key == "filmSize" && val.size() >= 3 && val.front() == '[' && val.back() == ']' ) {
					std::string inner = val.substr( 1, val.size() - 2 );
					for ( char& ch : inner )
						if ( ch == ',' ) ch = ' ';
					std::stringstream ss( inner );
					ss >> nextFilm.x >> nextFilm.y;
				}
			} else if ( hasItem ) {
				if ( key == "radius" ) {
					std::string low = val;
					for ( char& c : low )
						c = char( std::tolower( static_cast< unsigned char >( c ) ) );
					cur.radius = ( low == "inf" || low == "+inf" ) ? LENS_INF : ( ( low == "-inf" ) ? -LENS_INF : std::strtof( val.c_str(), nullptr ) );
				} else if ( key == "thickness" )
					cur.thickness = std::strtof( val.c_str(), nullptr );
				else if ( key == "semiAperture" )
					cur.semiAperture = std::strtof( val.c_str(), nullptr );
				else if ( key == "isAir" )
					cur.isAir = ( val == "true" || val == "1" );
				else if ( key == "ior" ) {
					cur.index = std::strtof( val.c_str(), nullptr );
					if ( cur.index <= 1.0005f ) cur.isAir = true;
				} else if ( key == "abbe" )
					cur.abbeNumber = std::strtof( val.c_str(), nullptr );
				else if ( key == "glassType" ) {
					cur.glassType = val;
					std::string gLow = val;
					for ( char& c : gLow )
						c = char( std::tolower( static_cast< unsigned char >( c ) ) );
					if ( gLow == "air" ) cur.isAir = true;
				}
			}
		}
		flushItem();
		name = std::move( nextName );
		source = std::move( nextSource );
		filmSize = nextFilm;
		interfaces = std::move( nextInterfaces );
		return true;
	}

	struct paraxialMetrics_t {
		float efl = 0.0f;
		float bfl = 0.0f;
		float fNumber = 0.0f;
		bool valid = false;
		bool hasFNum = false;
	};

	paraxialMetrics_t computeParaxialMetrics( float wavelengthUm = 0.58756f ) const {
		paraxialMetrics_t out{};
		if ( interfaces.empty() ) return out;

		auto evalIndex = [ & ]( const interfaceDescription_t& itf ) -> float {
			if ( itf.isAir ) return 1.0003f;
			const glm::vec2 ab = itf.cauchyCoefficients();
			return ab.x + ab.y / ( wavelengthUm * wavelengthUm );
		};

		const std::vector< uint8_t > codes = computeOccupancyCodes();

		// Locate aperture stop (prefer explicit 0b00 air-to-air stop; fallback to tightest semi-aperture)
		int stopIdx = -1;
		for ( size_t i = 0; i < interfaces.size(); ++i ) {
			if ( codes[ i ] == LENS_CODE_APERTURE ) {
				stopIdx = int( i );
				break;
			}
		}
		if ( stopIdx < 0 ) {
			float minSA = LENS_INF;
			for ( size_t i = 0; i < interfaces.size(); ++i ) {
				if ( interfaces[ i ].semiAperture > 0.0f && interfaces[ i ].semiAperture < minSA ) {
					minSA = interfaces[ i ].semiAperture;
					stopIdx = int( i );
				}
			}
		}

		// Column-major glm::mat2( col0={A, C}, col1={B, D} ) representing [ A  B ; C  D ]
		glm::mat2 M( 1.0f );
		float prevN = 1.0003f;
		float frontA = 1.0f;
		bool capturedStop = false;

		for ( size_t i = 0; i < interfaces.size(); ++i ) {
			const auto& itf = interfaces[ i ];
			const float nextN = evalIndex( itf );
			const bool isPlano = ( std::abs( itf.radius ) >= LENS_INF * 0.5f ) || ( std::abs( itf.radius ) <= 1e-5f );

			// 1. Refraction matrix (planar / aperture stop has powerTerm = 0)
			const float powerTerm = isPlano ? 0.0f : ( ( prevN - nextN ) / ( itf.radius * nextN ) );
			const glm::mat2 refract = glm::mat2( glm::vec2( 1.0f, powerTerm ), glm::vec2( 0.0f, prevN / nextN ) );
			M = refract * M;

			// Record front-group transfer matrix at the aperture stop plane
			if ( int( i ) == stopIdx ) {
				frontA = M[ 0 ][ 0 ];
				capturedStop = true;
			}

			// 2. Translation matrix to next interface (skip final air space to sensor)
			if ( i + 1 < interfaces.size() ) {
				const glm::mat2 translate = glm::mat2( glm::vec2( 1.0f, 0.0f ), glm::vec2( itf.thickness, 1.0f ) );
				M = translate * M;
			}
			prevN = nextN;
		}

		const float A = M[ 0 ][ 0 ];
		const float C = M[ 0 ][ 1 ];
		if ( std::abs( C ) > 1e-7f ) {
			out.efl = -1.0f / C;
			out.bfl = -A / C;
			out.valid = std::isfinite( out.efl ) && std::isfinite( out.bfl );

			if ( out.valid && capturedStop && stopIdx >= 0 && std::abs( frontA ) > 1e-5f ) {
				const float entrancePupilRadius = interfaces[ stopIdx ].semiAperture / std::abs( frontA );
				const float entrancePupilDiameter = 2.0f * entrancePupilRadius;
				if ( entrancePupilDiameter > 1e-5f ) {
					out.fNumber = std::abs( out.efl ) / entrancePupilDiameter;
					out.hasFNum = std::isfinite( out.fNumber );
				}
			}
		}
		return out;
	}
	float estimateFocusAdjust( float objectDistMm, float wavelengthUm = 0.5461f ) const {
		if ( interfaces.empty() ) return 0.0f;
		auto evalN = [ & ]( const interfaceDescription_t& itf ) -> float {
			if ( itf.isAir || itf.index <= 1.0005f ) return 1.0003f;
			const glm::vec2 ab = itf.cauchyCoefficients();
			return ab.x + ab.y / ( wavelengthUm * wavelengthUm );
		};
		const float objZ = -std::max( 1.0f, objectDistMm );
		const float maxR = interfaces[ 0 ].semiAperture * 0.98f;
		float sumYM = 0.0f, sumM2 = 0.0f;
		for ( int s = 1; s <= 64; ++s ) {
			const float t = float( s ) / 64.0f;
			const float y0 = maxR * ( 0.015f + 0.985f * t * t );
			glm::vec2 pos{ 0.0f, y0 };
			glm::vec2 dir = glm::normalize( pos - glm::vec2( objZ, 0.0f ) );
			float prevN = 1.0003f, zCur = 0.0f;
			bool ok = true;
			for ( size_t i = 0; i < interfaces.size(); ++i ) {
				const auto& itf = interfaces[ i ];
				const float nextN = evalN( itf );
				const float sa = itf.semiAperture * ( ( itf.isAir && i > 0 && i + 1 < interfaces.size() ) ? apertureAdjust : 1.0f );
				const bool isPlano = ( std::abs( itf.radius ) >= LENS_INF * 0.5f ) || ( std::abs( itf.radius ) <= 1e-5f );
				glm::vec2 hit = pos, nrm{ -1.0f, 0.0f };
				if ( isPlano ) {
					hit = pos + dir * ( ( zCur - pos.x ) / std::max( 1e-6f, dir.x ) );
				} else {
					const float R = itf.radius, absR = std::abs( R );
					const glm::vec2 ctr{ zCur + R, 0.0f }, oc = pos - ctr;
					const float b = glm::dot( oc, dir ), disc = b * b - ( glm::dot( oc, oc ) - absR * absR );
					if ( disc < 0.0f ) {
						ok = false;
						break;
					}
					const float sq = std::sqrt( disc ), t = ( R > 0.0f ) ? ( -b - sq ) : ( -b + sq );
					hit = pos + dir * t;
					nrm = glm::normalize( hit - ctr );
					if ( glm::dot( nrm, dir ) > 0.0f ) nrm = -nrm;
				}
				if ( std::abs( hit.y ) > sa ) {
					ok = false;
					break;
				}
				const float eta = prevN / nextN, cosI = -glm::dot( nrm, dir );
				const float sinT2 = eta * eta * std::max( 0.0f, 1.0f - cosI * cosI );
				if ( sinT2 >= 1.0f ) {
					ok = false;
					break;
				}
				dir = glm::normalize( eta * dir + ( eta * cosI - std::sqrt( 1.0f - sinT2 ) ) * nrm );
				pos = hit;
				prevN = nextN;
				zCur += itf.thickness;
			}
			if ( ok && std::abs( dir.x ) > 1e-5f ) {
				const float m = dir.y / dir.x;
				const float yAtNom = pos.y + m * ( zCur - pos.x );
				sumYM += yAtNom * m;
				sumM2 += m * m;
			}
		}
		if ( sumM2 <= 1e-12f ) {
			const auto pm = computeParaxialMetrics( wavelengthUm );
			return pm.valid ? std::clamp( pm.bfl - interfaces.back().thickness, -120.0f, 120.0f ) : 0.0f;
		}
		return std::clamp( -sumYM / sumM2, -120.0f, 120.0f );
	}

	gpuLensDescription_t packGpuDescription() const {
		gpuLensDescription_t out{};
		out.filmSize = filmSize;
		out.apertureAdjust = apertureAdjust;
		out.focusAdjust = focusAdjust;

		const uint32_t count = std::min< uint32_t >( uint32_t( interfaces.size() ), MAX_LENS_INTERFACES );
		const std::vector< uint8_t > c = computeOccupancyCodes();
		out.numElements = float( count );
		float currentZ = 0.0f;
		glm::vec2 prevC = { 1.0003f, 0.0f };

		for ( uint32_t i = 0; i < count; ++i ) {
			const interfaceDescription_t& src = interfaces[ i ];
			gpuInterfaceDescription_t& dst = out.interfaces[ i ];
			const glm::vec2 nextC = src.cauchyCoefficients();
			const bool isPlano = std::abs( src.radius ) >= LENS_INF * 0.5f;
			const float ratio = isPlano ? 0.0f : std::clamp( src.semiAperture / std::abs( src.radius ), 0.0f, 1.0f );

			dst.radius = isPlano ? 0.0f : src.radius;
			dst.axisPos = currentZ;
			dst.semiAperture = src.semiAperture;
			dst.cosTerm = std::sqrt( std::max( 0.0f, 1.0f - ratio * ratio ) );
			dst.frontCauchyA = prevC.x;
			dst.frontCauchyB = prevC.y;
			dst.backCauchyA = nextC.x;
			dst.backCauchyB = nextC.y;
			dst.interfaceCode = int32_t( c[ i ] );

			out.maxSemiAperture = std::max( out.maxSemiAperture, src.semiAperture );
			out.rearElementSA = src.semiAperture;
			out.rearElementZ = currentZ;
			currentZ += src.thickness;
			prevC = nextC;
		}
		out.totalSystemThickness = currentZ + focusAdjust;
		return out;
	}
};

#endif
