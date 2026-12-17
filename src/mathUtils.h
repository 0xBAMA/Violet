// =============================================================================
// mathUtils.h - Math, Remapping, Formatting & RNG Utilities
// =============================================================================
#ifndef MATHUTILS_H
#define MATHUTILS_H

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fmt/format.h>
#include <glm/glm.hpp>
#include <random>
#include <string>
#include <string_view>

inline std::string fixedWidthInt( int64_t value, int32_t width = 5, char fill = '0' ) {
	return ( fmt::format( fmt::runtime( "{:{}>{}}" ), value, fill, width ) );
}

inline std::string fixedWidthFloat( float value, int32_t beforeDot, int32_t afterDot, char fill = ' ' ) {
	const int32_t totalWidth = beforeDot + 1 + afterDot;
	return ( fmt::format( fmt::runtime( "{:{}>{}.{}f}" ), value, fill, totalWidth, afterDot ) );
}

inline std::string withThousandsSeparator( uint64_t value ) {
	std::string s = std::to_string( value );
	for ( int i = int( s.length() ) - 3; i > 0; i -= 3 ) {
		s.insert( size_t( i ), "," );
	}
	return ( s );
}

inline glm::vec3 hexToVec3( std::string_view hex ) {
	if ( !hex.empty() && hex.front() == '#' ) hex.remove_prefix( 1 );
	if ( hex.size() < 6 ) return ( glm::vec3( 0.0f ) );
	uint32_t rgb = 0;
	std::from_chars( hex.data(), hex.data() + 6, rgb, 16 );
	return ( glm::vec3( float( ( rgb >> 16 ) & 0xFF ) / 255.0f, float( ( rgb >> 8 ) & 0xFF ) / 255.0f, float( rgb & 0xFF ) / 255.0f ) );
}

inline float rangeRemap( float value, float inLow, float inHigh, float outLow, float outHigh ) {
	return ( outLow + ( value - inLow ) * ( outHigh - outLow ) / ( inHigh - inLow ) );
}

inline uint32_t nextPowerOfTwo( uint32_t n ) {
	if ( n <= 1 ) return ( 1 );
	uint32_t msb = 0;
	n -= 1;
	while ( n >>= 1 )
		++msb;
	return ( 1u << ( msb + 1 ) );
}

inline int64_t intPow( int64_t base, uint8_t exp ) {
	static constexpr uint8_t highestBitSet[ 64 ] = { 0, 1, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5,  5, 5,
							 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,  6, 6,
							 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 255 };
	int64_t result				     = 1;
	const uint8_t tag			     = ( exp < 64 ) ? highestBitSet[ exp ] : 255;
	switch ( tag ) {
		case 255:
			return ( base == 1 ) ? 1 : ( base == -1 ) ? ( 1 - 2 * ( exp & 1 ) ) : 0;
		case 6:
			if ( exp & 1 ) result *= base;
			exp >>= 1;
			base *= base;
			[[fallthrough]];
		case 5:
			if ( exp & 1 ) result *= base;
			exp >>= 1;
			base *= base;
			[[fallthrough]];
		case 4:
			if ( exp & 1 ) result *= base;
			exp >>= 1;
			base *= base;
			[[fallthrough]];
		case 3:
			if ( exp & 1 ) result *= base;
			exp >>= 1;
			base *= base;
			[[fallthrough]];
		case 2:
			if ( exp & 1 ) result *= base;
			exp >>= 1;
			base *= base;
			[[fallthrough]];
		case 1:
			if ( exp & 1 ) result *= base;
			[[fallthrough]];
		default:
			return ( result );
	}
}

inline float biasValue( float value, float bias ) {
	return ( value / ( ( ( ( 1.0f / bias ) - 2.0f ) * ( 1.0f - value ) ) + 1.0f ) );
}

inline float gainValue( float value, float gain ) {
	return ( value < 0.5f ) ? ( biasValue( value * 2.0f, gain ) * 0.5f ) : ( biasValue( value * 2.0f - 1.0f, 1.0f - gain ) * 0.5f + 0.5f );
}

inline float biasGain( float value, float slope, float threshold ) {
	constexpr float eps = 1e-10f;
	if ( value < threshold ) return ( ( value * threshold ) / ( value + slope * ( threshold - value ) + eps ) );
	return ( 1.0f + ( ( 1.0f - threshold ) * ( value - 1.0f ) ) / ( 1.0f - value - slope * ( threshold - value ) + eps ) );
}

class rng_t {
public:
	rng_t( float lo, float hi ) : dist( lo, hi ) {
		std::random_device r;
		std::seed_seq s{ r(), r(), r(), r(), r(), r(), r(), r() };
		gen.seed( s );
	}
	rng_t( float lo, float hi, uint64_t seed ) : gen( seed ), dist( lo, hi ) {}
	float operator()() { return ( dist( gen ) ); }

private:
	std::mt19937_64 gen;
	std::uniform_real_distribution< float > dist;
};

class rngN_t {
public:
	rngN_t( float center, float stddev ) : dist( center, stddev ) {
		std::random_device r;
		std::seed_seq s{ r(), r(), r(), r(), r(), r(), r(), r() };
		gen.seed( s );
	}
	rngN_t( float center, float stddev, uint64_t seed ) : gen( seed ), dist( center, stddev ) {}
	float operator()() { return ( dist( gen ) ); }

private:
	std::mt19937_64 gen;
	std::normal_distribution< float > dist;
};

class rngi_t {
public:
	rngi_t( int32_t lo, int32_t hi ) : dist( lo, hi ) {
		std::random_device r;
		std::seed_seq s{ r(), r(), r(), r(), r(), r(), r(), r() };
		gen.seed( s );
	}
	rngi_t( int32_t lo, int32_t hi, uint64_t seed ) : gen( seed ), dist( lo, hi ) {}
	int32_t operator()() { return ( dist( gen ) ); }

private:
	std::mt19937_64 gen;
	std::uniform_int_distribution< int32_t > dist;
};

#endif
