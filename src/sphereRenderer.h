#ifndef SPHERERENDERER_H
#define SPHERERENDERER_H
#include "vk/pipelineManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cstring>
#include <span>

struct spherePoint_t {
	glm::vec4 posRadius;
	glm::vec4 colorAlpha;
};

struct sphereRenderer_t {
	vulkanContext_t* vkCtx	     = nullptr;
	pipelineManager_t* pipelines = nullptr;
	allocatedImage_t* drawImage  = nullptr;
	allocatedImage_t* depthImage = nullptr;
	allocatedImage_t* pickImage  = nullptr;
	allocatedBuffer_t buffer{};
	uint32_t capacity = 0;
	uint32_t count	  = 0;

	void init( vulkanContext_t* ctx, pipelineManager_t* pm, allocatedImage_t* c, allocatedImage_t* d, allocatedImage_t* pImg = nullptr,
		   uint32_t cap = 256 ) {
		pickImage  = pImg;
		vkCtx	   = ctx;
		pipelines  = pm;
		drawImage  = c;
		depthImage = d;
		ensureCapacity( std::max( 1u, cap ) );
		rasterConfig_t cfg{};
		cfg.name	   = "Core_SphereRenderer";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/shaders/core/spherePoint.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/shaders/core/spherePoint.frag";
		cfg.drawImage	   = drawImage;
		cfg.pickImage	   = pickImage;
		cfg.depthImage	   = depthImage;
		cfg.depthTest = cfg.depthWrite = true;
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( buffer.buffer ); } } };
		pipelines->add( cfg );
	}
	void ensureCapacity( uint32_t n ) {
		if ( n <= capacity && buffer.buffer != VK_NULL_HANDLE ) return;
		uint32_t nc = std::max( 64u, capacity );
		while ( nc < n )
			nc *= 2u;
		if ( buffer.buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( buffer );
		buffer = vkCtx->createBuffer( size_t( nc ) * sizeof( spherePoint_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU,
					      "Core_SphereBuffer" );
		capacity = nc;
	}
	void upload( std::span< const spherePoint_t > pts ) {
		count = uint32_t( pts.size() );
		if ( !count ) return;
		ensureCapacity( count );
		std::memcpy( buffer.info.pMappedData, pts.data(), size_t( count ) * sizeof( spherePoint_t ) );
		if ( auto* p = pipelines->get( "Core_SphereRenderer" ); p && !p->descriptors.empty() )
			p->descriptors[ 0 ].size = size_t( count ) * sizeof( spherePoint_t );
	}
	void render( VkCommandBuffer cmd, descriptorAllocator_t& alloc, VkExtent2D ext, uint32_t seed, uint32_t frame, float dofAperture = 0.0f,
		     float dofFocusZ = 0.0f ) {
		if ( !count ) return;
		if ( auto* p = pipelines->get( "Core_SphereRenderer" ) ) {
			p->pushConstants.param0 = ( ext.width & 0xFFFFu ) | ( ( ext.height & 0xFFFFu ) << 16u );
			uint32_t apU16		= uint32_t( std::clamp( dofAperture / 0.25f, 0.0f, 1.0f ) * 65535.0f );
			uint32_t fzU16		= uint32_t( std::clamp( ( dofFocusZ + 1.0f ) * 0.5f, 0.0f, 1.0f ) * 65535.0f );
			p->pushConstants.param1 = apU16 | ( fzU16 << 16u );
			p->rasterCfg.dispatch	= [ n = count ]( VkCommandBuffer c ) { vkCmdDraw( c, 6, n, 0, 0 ); };
			p->invoke( cmd, vkCtx->device, alloc, seed, frame );
		}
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