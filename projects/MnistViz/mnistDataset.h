// =============================================================================
// mnistDataset.h - Big-Endian IDX Binary Loader for MNIST
// =============================================================================
#ifndef MNISTDATASET_H
#define MNISTDATASET_H

#include <array>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

struct mnistSample_t {
	uint8_t label = 0;
	std::array< float, 28 * 28 > pixels{};
};

struct mnistDataset_t {
	std::vector< mnistSample_t > train;
	std::vector< mnistSample_t > test;
	bool loaded = false;

	static uint32_t readBigEndianU32( std::ifstream& file ) {
		uint32_t val = 0;
		file.read( reinterpret_cast< char* >( &val ), sizeof( val ) );
		if constexpr ( std::endian::native == std::endian::little ) {
			val = ( ( val & 0x000000FFu ) << 24u ) | ( ( val & 0x0000FF00u ) << 8u ) | ( ( val & 0x00FF0000u ) >> 8u ) |
			      ( ( val & 0xFF000000u ) >> 24u );
		}
		return ( val );
	}

	static bool loadSplit( const std::filesystem::path& imgPath, const std::filesystem::path& lblPath, std::vector< mnistSample_t >& out ) {
		std::ifstream imgFile( imgPath, std::ios::binary );
		std::ifstream lblFile( lblPath, std::ios::binary );
		if ( !imgFile.is_open() || !lblFile.is_open() ) return ( false );

		uint32_t imgMagic = readBigEndianU32( imgFile );
		uint32_t imgCount = readBigEndianU32( imgFile );
		uint32_t rows	  = readBigEndianU32( imgFile );
		uint32_t cols	  = readBigEndianU32( imgFile );

		uint32_t lblMagic = readBigEndianU32( lblFile );
		uint32_t lblCount = readBigEndianU32( lblFile );
		if ( imgMagic != 2051u || lblMagic != 2049u || imgCount != lblCount || rows != 28u || cols != 28u ) return ( false );

		out.resize( imgCount );
		std::vector< uint8_t > rawBuf( 28 * 28 );
		for ( uint32_t i = 0; i < imgCount; ++i ) {
			uint8_t lbl = 0;
			lblFile.read( reinterpret_cast< char* >( &lbl ), 1 );
			imgFile.read( reinterpret_cast< char* >( rawBuf.data() ), rawBuf.size() );
			out[ i ].label = lbl;
			for ( size_t p = 0; p < rawBuf.size(); ++p ) {
				out[ i ].pixels[ p ] = float( rawBuf[ p ] ) / 255.0f;
			}
		}
		return ( true );
	}

	bool loadFromDirectory( const std::filesystem::path& dir ) {
		train.clear();
		test.clear();
		bool okTrain = loadSplit( dir / "train-images.idx3-ubyte", dir / "train-labels.idx1-ubyte", train ) ||
			       loadSplit( dir / "train-images-idx3-ubyte", dir / "train-labels-idx1-ubyte", train );
		bool okTest = loadSplit( dir / "t10k-images.idx3-ubyte", dir / "t10k-labels.idx1-ubyte", test ) ||
			      loadSplit( dir / "t10k-images-idx3-ubyte", dir / "t10k-labels-idx1-ubyte", test );
		loaded = okTrain && okTest && !train.empty();
		return ( loaded );
	}
};

#endif
