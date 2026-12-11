#ifndef PRISMRENDERER_H
#define PRISMRENDERER_H

#include "image.h"
#include "lineRenderer.h"
#include "vk/bindlessTypes.h"
#include "vk/pipelineManager.h"
#include "vk/textureManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

struct pbrMaterialSet_t {
	std::string name;
	uint32_t albedoTexId = bindless::INVALID_HANDLE;
	uint32_t dispTexId   = bindless::INVALID_HANDLE;
	uint32_t armTexId    = bindless::INVALID_HANDLE;
	uint32_t norTexId    = bindless::INVALID_HANDLE;
};

struct alignas( 16 ) prismParam_t {
	glm::vec4 v0Height;
	glm::vec4 v1TexId;
	glm::vec4 v2Pick;
	glm::vec4 uv01;
	glm::vec4 uv2Scale;
	glm::vec4 colorAmp;

	static float encodeUint( uint32_t v ) {
		float f = 0.0f;
		std::memcpy( &f, &v, sizeof( uint32_t ) );
		return ( f );
	}

	static prismParam_t make( glm::vec3 b0, glm::vec3 b1, glm::vec3 b2, float height, uint32_t dispTexId, uint32_t albedoTexId = 0xFFFFu,
				  uint32_t armTexId = 0xFFFFu, uint32_t norTexId = 0xFFFFu, glm::vec3 tint = glm::vec3( 1.0f ), float amp = 0.85f,
				  float uvScale = 1.0f, uint32_t pickId = 0u, bool flipNormal = false ) {
		uint32_t packedTex  = ( ( dispTexId & 0xFFFFu ) << 16u ) | ( albedoTexId & 0xFFFFu );
		uint32_t packedMeta = ( ( armTexId & 0xFFFFu ) << 16u ) | ( norTexId & 0xFFFFu );
		float signedAmp	    = flipNormal ? -std::abs( amp ) : std::abs( amp );
		return { glm::vec4( b0, height ),
			 glm::vec4( b1, encodeUint( packedTex ) ),
			 glm::vec4( b2, encodeUint( pickId ) ),
			 glm::vec4( 0.0f, 0.0f, 1.0f, 0.0f ),
			 glm::vec4( 0.5f, 1.0f, uvScale, encodeUint( packedMeta ) ),
			 glm::vec4( tint, signedAmp ) };
	}

	static void appendQuad( std::vector< prismParam_t >& outPrisms, glm::vec3 p00, glm::vec3 p10, glm::vec3 p11, glm::vec3 p01, float height,
				const pbrMaterialSet_t& mat, float amp = 0.85f, float uvScale = 1.0f, uint32_t pickId = 0u,
				bool flipNormal = false ) {
		uint32_t id0	= ( pickId & 0x1FFFFFFFu ) | ( 0x3u << 29u );
		uint32_t id1	= ( pickId & 0x1FFFFFFFu ) | ( 0x6u << 29u );
		prismParam_t t0 = make( p00, p10, p11, height, mat.dispTexId, mat.albedoTexId, mat.armTexId, mat.norTexId, glm::vec3( 1.0f ), amp,
					uvScale, id0, flipNormal );
		t0.uv01		= glm::vec4( 0.0f, 0.0f, 1.0f, 0.0f );
		t0.uv2Scale.x	= 1.0f;
		t0.uv2Scale.y	= 1.0f;
		prismParam_t t1 = make( p00, p11, p01, height, mat.dispTexId, mat.albedoTexId, mat.armTexId, mat.norTexId, glm::vec3( 1.0f ), amp,
					uvScale, id1, flipNormal );
		t1.uv01		= glm::vec4( 0.0f, 0.0f, 1.0f, 1.0f );
		t1.uv2Scale.x	= 0.0f;
		t1.uv2Scale.y	= 1.0f;
		outPrisms.push_back( t0 );
		outPrisms.push_back( t1 );
	}

	void appendWireframeLines( std::vector< lineVert_t >& outLines, glm::vec4 lineColor ) const {
		float flip   = ( colorAmp.a < 0.0f ) ? -1.0f : 1.0f;
		glm::vec3 b0 = glm::vec3( v0Height ), b1 = glm::vec3( v1TexId ), b2 = glm::vec3( v2Pick );
		glm::vec3 ext = glm::normalize( glm::cross( b1 - b0, b2 - b0 ) ) * flip * v0Height.w;
		glm::vec3 t0 = b0 + ext, t1 = b1 + ext, t2 = b2 + ext;
		float zp  = lineVert_t::encodePick( 0u );
		auto edge = [ & ]( glm::vec3 a, glm::vec3 b ) {
			outLines.push_back( { glm::vec4( a, zp ), lineColor } );
			outLines.push_back( { glm::vec4( b, zp ), lineColor } );
		};
		edge( b0, b1 );
		edge( b1, b2 );
		edge( b2, b0 );
		edge( t0, t1 );
		edge( t1, t2 );
		edge( t2, t0 );
		edge( b0, t0 );
		edge( b1, t1 );
		edge( b2, t2 );
	}
};

struct prismRenderer_t {
	vulkanContext_t* vkCtx	     = nullptr;
	pipelineManager_t* pipelines = nullptr;
	allocatedImage_t *drawImage = nullptr, *depthImage = nullptr, *pickImage = nullptr;
	allocatedBuffer_t buffer{};
	uint32_t capacity = 0, count = 0;

	void init( vulkanContext_t* ctx, pipelineManager_t* pm, allocatedImage_t* c, allocatedImage_t* d, allocatedImage_t* pImg = nullptr,
		   uint32_t cap = 256 ) {
		vkCtx	   = ctx;
		pipelines  = pm;
		drawImage  = c;
		depthImage = d;
		pickImage  = pImg;
		ensureCapacity( std::max( 16u, cap ) );
		rasterConfig_t cfg{};
		cfg.name	   = "Core_PrismRenderer";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/shaders/core/prismMesh.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/shaders/core/prismMesh.frag";
		cfg.drawImage	   = drawImage;
		cfg.pickImage	   = pickImage;
		cfg.depthImage	   = depthImage;
		cfg.topology	   = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		cfg.blendMode	   = blendMode_t::NONE;
		cfg.depthTest	   = true;
		cfg.depthWrite	   = true;
		cfg.descriptors	   = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( buffer.buffer ); } } };
		pipelines->add( cfg );
	}

	void ensureCapacity( uint32_t n ) {
		if ( n <= capacity && buffer.buffer != VK_NULL_HANDLE ) return;
		uint32_t nc = std::max( 64u, capacity );
		while ( nc < n )
			nc *= 2u;
		if ( buffer.buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( buffer );
		buffer = vkCtx->createBuffer( size_t( nc ) * sizeof( prismParam_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU,
					      "Core_PrismBuffer" );
		capacity = nc;
	}

	void upload( std::span< const prismParam_t > prisms ) {
		count = uint32_t( prisms.size() );
		if ( !count ) return;
		ensureCapacity( count );
		std::memcpy( buffer.info.pMappedData, prisms.data(), size_t( count ) * sizeof( prismParam_t ) );
		if ( auto* p = pipelines->get( "Core_PrismRenderer" ); p && !p->descriptors.empty() )
			p->descriptors[ 0 ].size = size_t( count ) * sizeof( prismParam_t );
	}

	void render( VkCommandBuffer cmd, descriptorAllocator_t& alloc, VkExtent2D ext, uint32_t seed, uint32_t frame, float dofAperture = 0.0f,
		     float dofFocusZ = 0.0f ) {
		if ( !count ) return;
		if ( auto* p = pipelines->get( "Core_PrismRenderer" ) ) {
			p->pushConstants.param0 = ( ext.width & 0xFFFFu ) | ( ( ext.height & 0xFFFFu ) << 16u );
			p->pushConstants.param1 = uint32_t( std::clamp( dofAperture / 0.25f, 0.0f, 1.0f ) * 65535.0f ) |
						  ( uint32_t( std::clamp( ( dofFocusZ + 1.0f ) * 0.5f, 0.0f, 1.0f ) * 65535.0f ) << 16u );
			p->rasterCfg.dispatch = [ n = count * 24u ]( VkCommandBuffer c ) { vkCmdDraw( c, n, 1, 0, 0 ); };
			p->invoke( cmd, vkCtx->device, alloc, seed, frame );
		}
	}

	static std::vector< pbrMaterialSet_t > loadMaterialLibrary( textureManager_t& textures, const std::filesystem::path& materialsRoot ) {
		namespace fs = std::filesystem;
		std::vector< pbrMaterialSet_t > sets;
		std::error_code ec;
		if ( !fs::exists( materialsRoot, ec ) ) return sets;
		std::vector< fs::path > dirs;
		for ( const auto& e : fs::directory_iterator( materialsRoot, ec ) )
			if ( e.is_directory( ec ) ) dirs.push_back( e.path() );
		std::sort( dirs.begin(), dirs.end() );
		for ( const auto& dir : dirs ) {
			fs::path td = fs::exists( dir / "textures", ec ) ? ( dir / "textures" ) : dir;
			pbrMaterialSet_t m{};
			m.name = dir.filename().string();
			for ( const auto& f : fs::directory_iterator( td, ec ) ) {
				if ( !f.is_regular_file( ec ) ) continue;
				std::string fn = f.path().filename().string();
				if ( fn.find( "_diff_" ) != std::string::npos )
					m.albedoTexId = textures.loadPNG( m.name + "_diff", f.path().generic_string() );
				else if ( fn.find( "_disp_" ) != std::string::npos )
					m.dispTexId = textures.loadPNG( m.name + "_disp", f.path().generic_string() );
				else if ( fn.find( "_arm_" ) != std::string::npos )
					m.armTexId = textures.loadPNG( m.name + "_arm", f.path().generic_string() );
				else if ( fn.find( "_rough_" ) != std::string::npos && m.armTexId == bindless::INVALID_HANDLE )
					m.armTexId = textures.loadPNG( m.name + "_rough", f.path().generic_string() );
				else if ( fn.find( "_nor_gl_" ) != std::string::npos )
					m.norTexId = textures.loadPNG( m.name + "_nor", f.path().generic_string() );
			}
			if ( m.dispTexId != bindless::INVALID_HANDLE || m.albedoTexId != bindless::INVALID_HANDLE ) sets.push_back( std::move( m ) );
		}
		return sets;
	}

	static uint32_t generateOctaveNoiseTexture( textureManager_t& textures, const std::string& name, uint32_t res = 256, int octaves = 5 ) {
		image4u_t img{ res, res };
		auto h2 = []( int x, int y, int per ) {
			uint32_t h = uint32_t( ( ( x % per ) + per ) % per ) * 374761393u + uint32_t( ( ( y % per ) + per ) % per ) * 668265263u +
				     uint32_t( per ) * 1442695041u;
			h = ( h ^ ( h >> 13u ) ) * 1274126177u;
			return float( ( h ^ ( h >> 16u ) ) & 0xFFFFu ) / 65535.0f;
		};
		for ( uint32_t y = 0; y < res; ++y )
			for ( uint32_t x = 0; x < res; ++x ) {
				float u = float( x ) / float( res ), v = float( y ) / float( res ), sum = 0.0f, amp = 0.5f, norm = 0.0f;
				int per = 4;
				for ( int o = 0; o < octaves; ++o ) {
					float fx = u * per, fy = v * per;
					int x0 = int( std::floor( fx ) ), y0 = int( std::floor( fy ) );
					float tx = fx - x0, ty = fy - y0;
					tx = tx * tx * ( 3.0f - 2.0f * tx );
					ty = ty * ty * ( 3.0f - 2.0f * ty );
					sum += glm::mix( glm::mix( h2( x0, y0, per ), h2( x0 + 1, y0, per ), tx ),
							 glm::mix( h2( x0, y0 + 1, per ), h2( x0 + 1, y0 + 1, per ), tx ), ty ) *
					       amp;
					norm += amp;
					amp *= 0.5f;
					per *= 2;
				}
				uint8_t b = uint8_t( std::clamp( sum / norm, 0.0f, 1.0f ) * 255.0f + 0.5f );
				img.setAt( x, y, color4u_t{ { b, b, b, 255 } } );
			}
		return textures.uploadRGBA8( name, img, false );
	}

	void shutdown() {
		if ( vkCtx && buffer.buffer ) {
			vkCtx->destroyBuffer( buffer );
			buffer = {};
		}
		capacity = count = 0;
	}
};
#endif
