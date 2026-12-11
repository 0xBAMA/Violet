// =============================================================================
// image.h - Templated CPU Image Container, STB I/O & Filtered CPU Samplers
// =============================================================================
#ifndef IMAGE_H
#define IMAGE_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fmt/format.h>
#include <glm/glm.hpp>
using color4u_t = std::array< uint8_t, 4 >;
#include <stb_image.h>
#include <stb_image_resize2.h>
#include <stb_image_write.h>
#include <string>
#include <tinyexr.h>
#include <type_traits>
#include <vector>

enum class samplerMode_t { NEAREST, LINEAR, BICUBIC };

template < typename T, int N > class image_t {
	static_assert( N >= 1 && N <= 4, "image_t supports 1 to 4 channels" );
	static_assert( std::is_same_v< T, uint8_t > || std::is_same_v< T, float >, "image_t supports uint8_t or float" );

public:
	struct color_t {
		std::array< T, N > data{};
		color_t() = default;
		color_t( std::array< T, N > init ) : data( init ) {}
		T operator[]( int c ) const { return ( data[ c ] ); }
		T& operator[]( int c ) { return ( data[ c ] ); }
	};

	image_t() = default;
	image_t( uint32_t w, uint32_t h ) : width( w ), height( h ), pixels( size_t( w ) * h * N, T( 0 ) ) {}
	image_t( uint32_t w, uint32_t h, const T* src ) : width( w ), height( h ), pixels( src, src + size_t( w ) * h * N ) {}
	explicit image_t( const std::string& path ) { load( path ); }

	bool loadEXR( const std::string& path ) {
		float* rgba = nullptr;
		int w = 0, h = 0;
		if ( LoadEXR( &rgba, &w, &h, path.c_str(), nullptr ) != TINYEXR_SUCCESS || !rgba ) return ( false );
		width  = uint32_t( w );
		height = uint32_t( h );
		pixels.resize( size_t( width ) * height * N );
		for ( size_t i = 0; i < size_t( width ) * height; ++i ) {
			for ( int c = 0; c < N; ++c ) {
				float v = rgba[ i * 4 + c ];
				if constexpr ( std::is_same_v< T, float > )
					pixels[ i * N + c ] = v;
				else
					pixels[ i * N + c ] = uint8_t( std::clamp( v * 255.0f, 0.0f, 255.0f ) + 0.5f );
			}
		}
		free( rgba );
		return ( true );
	}

	bool load( const std::string& path ) {
		if ( path.size() >= 4 ) {
			std::string ext = path.substr( path.size() - 4 );
			for ( auto& c : ext )
				c = char( std::tolower( static_cast< unsigned char >( c ) ) );
			if ( ext == ".exr" ) return ( loadEXR( path ) );
		}
		int w = 0, h = 0, comp = 0;
		if constexpr ( std::is_same_v< T, float > ) {
			float* raw = stbi_loadf( path.c_str(), &w, &h, &comp, N );
			if ( !raw ) {
				fmt::print( stderr, "image_t: failed to load '{}'\n", path );
				return ( false );
			}
			width  = uint32_t( w );
			height = uint32_t( h );
			pixels.assign( raw, raw + size_t( width ) * height * N );
			stbi_image_free( raw );
			return ( true );
		} else {
			uint8_t* raw = stbi_load( path.c_str(), &w, &h, &comp, N );
			if ( !raw ) {
				fmt::print( stderr, "image_t: failed to load '{}'\n", path );
				return ( false );
			}
			width  = uint32_t( w );
			height = uint32_t( h );
			pixels.assign( raw, raw + size_t( width ) * height * N );
			stbi_image_free( raw );
			return ( true );
		}
	}

	bool savePNG( const std::string& path ) const {
		if ( width == 0 || height == 0 ) return ( false );
		if constexpr ( std::is_same_v< T, uint8_t > ) {
			return ( stbi_write_png( path.c_str(), int( width ), int( height ), N, pixels.data(), int( width * N ) ) != 0 );
		} else {
			std::vector< uint8_t > u8( pixels.size() );
			for ( size_t i = 0; i < pixels.size(); ++i )
				u8[ i ] = uint8_t( std::clamp( pixels[ i ] * 255.0f, 0.0f, 255.0f ) + 0.5f );
			return ( stbi_write_png( path.c_str(), int( width ), int( height ), N, u8.data(), int( width * N ) ) != 0 );
		}
	}

	bool saveHDR( const std::string& path ) const {
		if ( width == 0 || height == 0 ) return ( false );
		if constexpr ( std::is_same_v< T, float > ) {
			return ( stbi_write_hdr( path.c_str(), int( width ), int( height ), N, pixels.data() ) != 0 );
		} else {
			std::vector< float > f32( pixels.size() );
			for ( size_t i = 0; i < pixels.size(); ++i )
				f32[ i ] = float( pixels[ i ] ) / 255.0f;
			return ( stbi_write_hdr( path.c_str(), int( width ), int( height ), N, f32.data() ) != 0 );
		}
	}

	void resize( uint32_t newW, uint32_t newH ) {
		if ( newW == 0 || newH == 0 || width == 0 || height == 0 ) return;
		std::vector< T > resized( size_t( newW ) * newH * N );
		constexpr auto layout = ( N == 1 ) ? STBIR_1CHANNEL : ( N == 2 ) ? STBIR_2CHANNEL : ( N == 3 ) ? STBIR_RGB : STBIR_RGBA;
		if constexpr ( std::is_same_v< T, uint8_t > ) {
			stbir_resize_uint8_linear( pixels.data(), int( width ), int( height ), 0, resized.data(), int( newW ), int( newH ), 0,
						   layout );
		} else {
			stbir_resize_float_linear( pixels.data(), int( width ), int( height ), 0, resized.data(), int( newW ), int( newH ), 0,
						   layout );
		}
		width  = newW;
		height = newH;
		pixels = std::move( resized );
	}

	void clearTo( color_t c ) {
		for ( uint32_t y = 0; y < height; ++y )
			for ( uint32_t x = 0; x < width; ++x )
				setAt( x, y, c );
	}

	void flipVertical() {
		const size_t rowBytes = size_t( width ) * N * sizeof( T );
		std::vector< T > rowTmp( size_t( width ) * N );
		for ( uint32_t y = 0; y < height / 2; ++y ) {
			T* top = &pixels[ size_t( y ) * width * N ];
			T* bot = &pixels[ size_t( height - 1 - y ) * width * N ];
			std::memcpy( rowTmp.data(), top, rowBytes );
			std::memcpy( top, bot, rowBytes );
			std::memcpy( bot, rowTmp.data(), rowBytes );
		}
	}

	color_t getAt( int32_t x, int32_t y ) const {
		color_t c{};
		if ( width == 0 || height == 0 ) return ( c );
		const uint32_t cx = uint32_t( std::clamp( x, 0, int32_t( width ) - 1 ) );
		const uint32_t cy = uint32_t( std::clamp( y, 0, int32_t( height ) - 1 ) );
		const size_t idx  = ( size_t( cy ) * width + cx ) * N;
		for ( int ch = 0; ch < N; ++ch )
			c[ ch ] = pixels[ idx + ch ];
		return ( c );
	}

	void setAt( uint32_t x, uint32_t y, color_t c ) {
		if ( x >= width || y >= height ) return;
		const size_t idx = ( size_t( y ) * width + x ) * N;
		for ( int ch = 0; ch < N; ++ch )
			pixels[ idx + ch ] = c[ ch ];
	}

	color_t sample( glm::vec2 uv, samplerMode_t mode = samplerMode_t::LINEAR ) const { return ( sample( uv.x, uv.y, mode ) ); }

	color_t sample( float u, float v, samplerMode_t mode = samplerMode_t::LINEAR ) const {
		if ( width == 0 || height == 0 ) return ( color_t{} );
		const float px = std::clamp( u, 0.0f, 1.0f ) * float( width - 1 );
		const float py = std::clamp( v, 0.0f, 1.0f ) * float( height - 1 );
		if ( mode == samplerMode_t::NEAREST ) return ( getAt( int32_t( std::round( px ) ), int32_t( std::round( py ) ) ) );

		const int32_t x0 = int32_t( std::floor( px ) ), y0 = int32_t( std::floor( py ) );
		const float fx = px - float( x0 ), fy = py - float( y0 );
		if ( mode == samplerMode_t::LINEAR ) {
			const color_t c00 = getAt( x0, y0 ), c10 = getAt( x0 + 1, y0 ), c01 = getAt( x0, y0 + 1 ), c11 = getAt( x0 + 1, y0 + 1 );
			color_t out{};
			for ( int ch = 0; ch < N; ++ch ) {
				const float val = glm::mix( glm::mix( float( c00[ ch ] ), float( c10[ ch ] ), fx ),
							    glm::mix( float( c01[ ch ] ), float( c11[ ch ] ), fx ), fy );
				out[ ch ]	= std::is_same_v< T, uint8_t > ? uint8_t( std::clamp( val, 0.0f, 255.0f ) + 0.5f ) : T( val );
			}
			return ( out );
		}

		auto catmull = []( float p0, float p1, float p2, float p3, float t ) -> float {
			const float t2 = t * t, t3 = t2 * t;
			return ( 0.5f * ( ( 2.0f * p1 ) + ( -p0 + p2 ) * t + ( 2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 ) * t2 +
					  ( -p0 + 3.0f * p1 - 3.0f * p2 + p3 ) * t3 ) );
		};

		color_t out{};
		for ( int ch = 0; ch < N; ++ch ) {
			float rows[ 4 ];
			for ( int j = -1; j <= 2; ++j ) {
				rows[ j + 1 ] = catmull( float( getAt( x0 - 1, y0 + j )[ ch ] ), float( getAt( x0, y0 + j )[ ch ] ),
							 float( getAt( x0 + 1, y0 + j )[ ch ] ), float( getAt( x0 + 2, y0 + j )[ ch ] ), fx );
			}
			const float val = catmull( rows[ 0 ], rows[ 1 ], rows[ 2 ], rows[ 3 ], fy );
			out[ ch ]	= std::is_same_v< T, uint8_t > ? uint8_t( std::clamp( val, 0.0f, 255.0f ) + 0.5f ) : T( val );
		}
		return ( out );
	}

	uint32_t getWidth() const { return ( width ); }
	uint32_t getHeight() const { return ( height ); }
	const T* data() const { return ( pixels.data() ); }
	T* data() { return ( pixels.data() ); }

private:
	uint32_t width	= 0;
	uint32_t height = 0;
	std::vector< T > pixels;
};

using image1u_t = image_t< uint8_t, 1 >;
using image3u_t = image_t< uint8_t, 3 >;
using image4u_t = image_t< uint8_t, 4 >;
using image1f_t = image_t< float, 1 >;
using image3f_t = image_t< float, 3 >;
using image4f_t = image_t< float, 4 >;

#endif
