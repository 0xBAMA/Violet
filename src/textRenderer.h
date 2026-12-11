#ifndef TEXTRENDERER_H
#define TEXTRENDERER_H

#include "image.h"
#include "vk/pipelineManager.h"
#include "vk/textureManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fmt/format.h>
#include <functional>
#include <glm/glm.hpp>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace cp437 {
constexpr uint8_t TOP_LEFT_DOUBLE     = 201;
constexpr uint8_t TOP_RIGHT_DOUBLE    = 187;
constexpr uint8_t BOTTOM_LEFT_DOUBLE  = 200;
constexpr uint8_t BOTTOM_RIGHT_DOUBLE = 188;
constexpr uint8_t VERTICAL_DOUBLE     = 186;
constexpr uint8_t HORIZONTAL_DOUBLE   = 205;

constexpr uint8_t TOP_LEFT_SINGLE     = 218;
constexpr uint8_t TOP_RIGHT_SINGLE    = 191;
constexpr uint8_t BOTTOM_LEFT_SINGLE  = 192;
constexpr uint8_t BOTTOM_RIGHT_SINGLE = 217;
constexpr uint8_t VERTICAL_SINGLE     = 179;
constexpr uint8_t HORIZONTAL_SINGLE   = 196;

constexpr uint8_t FILL_0   = 32;
constexpr uint8_t FILL_25  = 176;
constexpr uint8_t FILL_50  = 177;
constexpr uint8_t FILL_75  = 178;
constexpr uint8_t FILL_100 = 219;
} // namespace cp437

struct cChar_t {
	uint8_t r = 255, g = 255, b = 255, glyph = 0;
	cChar_t() = default;
	explicit cChar_t( uint8_t ch ) : glyph( ch ) {}
	cChar_t( glm::ivec3 col, uint8_t ch )
	    : r( uint8_t( std::clamp( col.r, 0, 255 ) ) ), g( uint8_t( std::clamp( col.g, 0, 255 ) ) ), b( uint8_t( std::clamp( col.b, 0, 255 ) ) ),
	      glyph( ch ) {}
};

struct fontFace_t {
	std::string textureName;
	uint32_t sampledIndex = bindless::INVALID_HANDLE;
	glm::ivec2 glyphSize  = { 8, 16 };
};

struct textLayer_t {
	std::string name, fontName;
	uint32_t cols = 0, rows = 0;
	int zOrder	      = 0;
	uint32_t scale	      = 1;
	glm::ivec2 offsetPx   = { 0, 0 };
	glm::ivec4 clipRectPx = { 0, 0, 0x7FFF, 0x7FFF };
	bool visible = true, dirty = true;
	std::vector< cChar_t > buffer;
	allocatedImage_t gpuImage;
	uint32_t sampledIndex = bindless::INVALID_HANDLE;

	mutable std::mutex bufferMtx;
	std::vector< std::jthread > cellWorkers;

	textLayer_t() = default;
	~textLayer_t() { stopWorkers(); }

	void stopWorkers() {
		for ( auto& t : cellWorkers )
			t.request_stop();
		cellWorkers.clear();
	}

	template < typename Fn > void spawnCellWorker( glm::uvec2 pos, Fn&& fn ) {
		cellWorkers.emplace_back( [ this, pos, f = std::forward< Fn >( fn ) ]( std::stop_token st ) { f( st, *this, pos ); } );
	}

	void clear() {
		std::scoped_lock lk( bufferMtx );
		std::fill( buffer.begin(), buffer.end(), cChar_t{} );
		dirty = true;
	}

	void writeChar( glm::uvec2 pos, uint8_t glyph, glm::ivec3 color = { 255, 255, 255 } ) {
		std::scoped_lock lk( bufferMtx );
		if ( pos.x < cols && pos.y < rows ) {
			buffer[ size_t( pos.y ) * cols + pos.x ] = cChar_t( color, glyph );
			dirty					 = true;
		}
	}

	void writeCChar( glm::uvec2 pos, cChar_t c ) {
		std::scoped_lock lk( bufferMtx );
		if ( pos.x < cols && pos.y < rows ) {
			buffer[ size_t( pos.y ) * cols + pos.x ] = c;
			dirty					 = true;
		}
	}

	cChar_t getChar( glm::uvec2 pos ) const {
		std::scoped_lock lk( bufferMtx );
		return ( pos.x < cols && pos.y < rows ) ? buffer[ size_t( pos.y ) * cols + pos.x ] : cChar_t{};
	}
	void writeString( glm::uvec2 minB, glm::uvec2 maxB, const std::string& str, glm::ivec3 color = { 255, 255, 255 } ) {
		std::scoped_lock lk( bufferMtx );
		glm::uvec2 cur = minB;
		for ( unsigned char c : str ) {
			if ( c == '\t' ) {
				cur.x += 2;
			} else if ( c == '\n' ) {
				cur.y++;
				cur.x = minB.x;
			} else if ( c == 0 ) {
				cur.x++;
			} else {
				if ( cur.x < cols && cur.y < rows ) {
					buffer[ size_t( cur.y ) * cols + cur.x ] = cChar_t( color, c );
					dirty					 = true;
				}
				cur.x++;
			}
			if ( cur.x >= maxB.x ) {
				cur.y++;
				cur.x = minB.x;
			}
			if ( cur.y >= maxB.y ) break;
		}
	}

	void writeString( glm::uvec2 pos, const std::string& str, glm::ivec3 color = { 255, 255, 255 } ) {
		writeString( pos, { cols, rows }, str, color );
	}

	void writeCCharVector( glm::uvec2 minB, glm::uvec2 maxB, const std::vector< cChar_t >& vec ) {
		std::scoped_lock lk( bufferMtx );
		glm::uvec2 cur = minB;
		for ( const auto& ch : vec ) {
			if ( ch.glyph == '\t' ) {
				cur.x += 2;
			} else if ( ch.glyph == '\n' ) {
				cur.y++;
				cur.x = minB.x;
			} else if ( ch.glyph == 0 ) {
				cur.x++;
			} else {
				if ( cur.x < cols && cur.y < rows ) {
					buffer[ size_t( cur.y ) * cols + cur.x ] = ch;
					dirty					 = true;
				}
				cur.x++;
			}
			if ( cur.x >= maxB.x ) {
				cur.y++;
				cur.x = minB.x;
			}
			if ( cur.y >= maxB.y ) break;
		}
	}

	void drawRectConstant( glm::uvec2 minB, glm::uvec2 maxB, cChar_t c ) {
		std::scoped_lock lk( bufferMtx );
		for ( uint32_t y = minB.y; y <= maxB.y && y < rows; ++y ) {
			for ( uint32_t x = minB.x; x <= maxB.x && x < cols; ++x ) {
				buffer[ size_t( y ) * cols + x ] = c;
			}
		}
		dirty = true;
	}

	template < typename... Args > void writeFmt( glm::uvec2 pos, glm::ivec3 color, fmt::format_string< Args... > fmtStr, Args&&... args ) {
		writeString( pos, fmt::format( fmtStr, std::forward< Args >( args )... ), color );
	}

	void drawBox( glm::uvec2 min, glm::uvec2 max, glm::ivec3 color = { 255, 255, 255 }, bool doubleBorder = true ) {
		if ( min.x >= max.x || min.y >= max.y ) return;
		const uint8_t tl = doubleBorder ? cp437::TOP_LEFT_DOUBLE : cp437::TOP_LEFT_SINGLE;
		const uint8_t tr = doubleBorder ? cp437::TOP_RIGHT_DOUBLE : cp437::TOP_RIGHT_SINGLE;
		const uint8_t bl = doubleBorder ? cp437::BOTTOM_LEFT_DOUBLE : cp437::BOTTOM_LEFT_SINGLE;
		const uint8_t br = doubleBorder ? cp437::BOTTOM_RIGHT_DOUBLE : cp437::BOTTOM_RIGHT_SINGLE;
		const uint8_t hz = doubleBorder ? cp437::HORIZONTAL_DOUBLE : cp437::HORIZONTAL_SINGLE;
		const uint8_t vt = doubleBorder ? cp437::VERTICAL_DOUBLE : cp437::VERTICAL_SINGLE;
		writeChar( min, tl, color );
		writeChar( { max.x, min.y }, tr, color );
		writeChar( { min.x, max.y }, bl, color );
		writeChar( max, br, color );
		for ( uint32_t x = min.x + 1; x < max.x; ++x ) {
			writeChar( { x, min.y }, hz, color );
			writeChar( { x, max.y }, hz, color );
		}
		for ( uint32_t y = min.y + 1; y < max.y; ++y ) {
			writeChar( { min.x, y }, vt, color );
			writeChar( { max.x, y }, vt, color );
		}
	}
};

struct textRenderer_t {
	vulkanContext_t* vkCtx	     = nullptr;
	bindlessRegistry_t* bindless = nullptr;
	textureManager_t* textures   = nullptr;
	pipelineManager_t* pipelines = nullptr;
	allocatedImage_t* targetImg  = nullptr;
	VkExtent2D screenSize	     = { 0, 0 };

	std::unordered_map< std::string, fontFace_t > fonts;
	std::vector< std::unique_ptr< textLayer_t > > layers;
	std::unordered_map< std::string, size_t > layerLookup;

	void allocateLayerImage( textLayer_t& layer ) {
		layer.gpuImage	   = vkCtx->createImage( { layer.cols, layer.rows, 1 }, VK_FORMAT_R8G8B8A8_UNORM,
							 VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "TextLayer_" + layer.name );
		layer.sampledIndex = bindless->registerSampledImage( layer.gpuImage.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		layer.dirty	   = true;
	}

	void destroyLayerImage( textLayer_t& layer ) {
		if ( layer.sampledIndex != bindless::INVALID_HANDLE ) {
			bindless->unregisterSampledImage( layer.sampledIndex );
			layer.sampledIndex = bindless::INVALID_HANDLE;
		}
		vkCtx->destroyImage( layer.gpuImage );
	}

	void init( vulkanContext_t* ctx, bindlessRegistry_t* reg, textureManager_t* tm, pipelineManager_t* pm, allocatedImage_t* drawImg,
		   VkExtent2D extent ) {
		vkCtx	   = ctx;
		bindless   = reg;
		textures   = tm;
		pipelines  = pm;
		targetImg  = drawImg;
		screenSize = extent;

		computeConfig_t cfg{};
		cfg.name	= "Core_TextRenderer";
		cfg.shaderPath	= PROJECT_ROOT_DIR "/shaders/core/font.comp";
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return ( resource_t( targetImg ) ); } } };
		pipelines->add( cfg );
	}

	bool registerFont( const std::string& fontName, const std::string& pngPath ) {
		image4u_t img( pngPath );
		if ( img.getWidth() == 0 || img.getHeight() == 0 ) return ( false );
		const std::string texName = "FontAtlas_" + fontName;
		uint32_t idx		  = textures->uploadRGBA8( texName, img, false );
		if ( idx == bindless::INVALID_HANDLE ) return ( false );
		fonts[ fontName ] = fontFace_t{ texName, idx, { int( img.getWidth() / 16 ), int( img.getHeight() / 16 ) } };
		return ( true );
	}

	textLayer_t& addLayer( const std::string& layerName, const std::string& fontName, glm::ivec2 offsetPx = { 0, 0 }, int zOrder = 0 ) {
		if ( auto it = layerLookup.find( layerName ); it != layerLookup.end() ) return ( *layers[ it->second ] );
		const fontFace_t& face = fonts.at( fontName );
		auto layer	       = std::make_unique< textLayer_t >();
		layer->name	       = layerName;
		layer->fontName	       = fontName;
		layer->zOrder	       = zOrder;
		layer->offsetPx	       = offsetPx;
		layer->cols	       = std::max( 1u, uint32_t( screenSize.width ) / uint32_t( std::max( 1, face.glyphSize.x ) ) );
		layer->rows	       = std::max( 1u, uint32_t( screenSize.height ) / uint32_t( std::max( 1, face.glyphSize.y ) ) );
		layer->buffer.resize( size_t( layer->cols ) * layer->rows );
		allocateLayerImage( *layer );
		size_t idx = layers.size();
		layers.push_back( std::move( layer ) );
		layerLookup[ layerName ] = idx;
		return ( *layers[ idx ] );
	}

	textLayer_t* getLayer( const std::string& layerName ) {
		auto it = layerLookup.find( layerName );
		return ( it != layerLookup.end() ) ? layers[ it->second ].get() : nullptr;
	}

	void resize( VkExtent2D newExtent ) {
		if ( newExtent.width == 0 || newExtent.height == 0 ) return;
		screenSize = newExtent;
		std::vector< textLayer_t* > ordered;
		for ( auto& lp : layers )
			ordered.push_back( lp.get() );
		std::stable_sort( ordered.begin(), ordered.end(),
				  []( const textLayer_t* a, const textLayer_t* b ) { return ( a->zOrder < b->zOrder ); } );
		for ( textLayer_t* layerPtr : ordered ) {
			auto& layer = *layerPtr;
			auto it	    = fonts.find( layer.fontName );
			if ( it == fonts.end() ) continue;
			uint32_t newCols = std::max( 1u, screenSize.width / uint32_t( std::max( 1, it->second.glyphSize.x ) ) );
			uint32_t newRows = std::max( 1u, screenSize.height / uint32_t( std::max( 1, it->second.glyphSize.y ) ) );
			if ( newCols == layer.cols && newRows == layer.rows ) continue;
			std::scoped_lock lk( layer.bufferMtx );
			std::vector< cChar_t > newBuf( size_t( newCols ) * newRows );
			for ( uint32_t y = 0; y < std::min( layer.rows, newRows ); ++y )
				for ( uint32_t x = 0; x < std::min( layer.cols, newCols ); ++x )
					newBuf[ size_t( y ) * newCols + x ] = layer.buffer[ size_t( y ) * layer.cols + x ];
			destroyLayerImage( layer );
			layer.cols   = newCols;
			layer.rows   = newRows;
			layer.buffer = std::move( newBuf );
			layer.dirty  = true;
			allocateLayerImage( layer );
		}
	}

	void render( VkCommandBuffer cmd, descriptorAllocator_t& frameAlloc, VkExtent2D extent, uint32_t seed, uint32_t frame ) {
		pipeline_t* pipe = pipelines->get( "Core_TextRenderer" );
		if ( !pipe || layers.empty() ) return;
		std::vector< textLayer_t* > ordered;
		ordered.reserve( layers.size() );
		for ( auto& lp : layers )
			ordered.push_back( lp.get() );
		std::stable_sort( ordered.begin(), ordered.end(),
				  []( const textLayer_t* a, const textLayer_t* b ) { return ( a->zOrder < b->zOrder ); } );
		for ( textLayer_t* layerPtr : ordered ) {
			auto& layer = *layerPtr;
			if ( !layer.visible ) continue;
			auto fontIt = fonts.find( layer.fontName );
			if ( fontIt == fonts.end() ) continue;
			{
				std::scoped_lock lk( layer.bufferMtx );
				if ( layer.dirty ) {
					vkCtx->uploadImage( layer.gpuImage, layer.buffer.data(), 4, false );
					layer.dirty = false;
				}
			}
			const uint32_t fontId = fontIt->second.sampledIndex & 0xFFFFu, dataId = layer.sampledIndex & 0xFFFFu;
			const uint32_t sc		     = std::max( 1u, layer.scale ) & 0xFFu;
			const uint32_t offX		     = uint32_t( int16_t( layer.offsetPx.x ) ) & 0xFFFFu;
			const uint32_t offY		     = uint32_t( int16_t( layer.offsetPx.y ) ) & 0xFFFFu;
			const uint32_t cx0		     = uint32_t( std::clamp( layer.clipRectPx.x, 0, 65535 ) );
			const uint32_t cy0		     = uint32_t( std::clamp( layer.clipRectPx.y, 0, 65535 ) );
			const uint32_t cx1		     = uint32_t( std::clamp( layer.clipRectPx.z, 0, 65535 ) );
			pipe->computeCfg.updatePushConstants = [ fontId, dataId, offX, offY, cx0, cy0, cx1 ]( VkCommandBuffer c, pipeline_t& p ) {
				p.pushConstants.wangSeed = ( p.pushConstants.wangSeed & 0xFFFF0000u ) | cx0;
				p.pushConstants.frame	 = cy0 | ( cx1 << 16u );
				p.pushConstants.param0	 = fontId | ( dataId << 16u );
				p.pushConstants.param1	 = offX | ( offY << 16u );
				vkCmdPushConstants( c, p.layout,
						    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, 0,
						    sizeof( pushConstants_t ), &p.pushConstants );
			};
			pipe->computeCfg.dispatch = [ extent ]( VkCommandBuffer c ) {
				vkCmdDispatch( c, ( extent.width + 7 ) / 8, ( extent.height + 7 ) / 8, 1 );
			};
			pipe->invoke( cmd, vkCtx->device, frameAlloc, ( seed & 0xFFFFu ) | ( sc << 16u ), frame );

			VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
			b.srcStageMask	   = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
			b.srcAccessMask	   = VK_ACCESS_2_SHADER_WRITE_BIT;
			b.dstStageMask	   = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
			b.dstAccessMask	   = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
			b.oldLayout	   = VK_IMAGE_LAYOUT_GENERAL;
			b.newLayout	   = VK_IMAGE_LAYOUT_GENERAL;
			b.image		   = targetImg->image;
			b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
			dep.imageMemoryBarrierCount = 1;
			dep.pImageMemoryBarriers    = &b;
			vkCmdPipelineBarrier2( cmd, &dep );
		}
	}

	void shutdown() {
		for ( auto& layerPtr : layers ) {
			layerPtr->stopWorkers();
			destroyLayerImage( *layerPtr );
		}
		layers.clear();
		layerLookup.clear();
		fonts.clear();
	}
};

#endif
