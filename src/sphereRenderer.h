#ifndef SPHERERENDERER_H
#define SPHERERENDERER_H
#include "vk/pipelineManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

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
	allocatedBuffer_t buffers[ FRAME_OVERLAP ]{};
	uint32_t capacities[ FRAME_OVERLAP ]{};
	uint32_t activeSlot = 0;
	uint32_t count	    = 0;
	std::vector< spherePoint_t > stagedPts;

	void init( vulkanContext_t* ctx, pipelineManager_t* pm, allocatedImage_t* c, allocatedImage_t* d, allocatedImage_t* pImg = nullptr,
		   uint32_t cap = 256 ) {
		pickImage  = pImg;
		vkCtx	   = ctx;
		pipelines  = pm;
		drawImage  = c;
		depthImage = d;
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s )
			ensureCapacity( s, std::max( 1u, cap ) );
		rasterConfig_t cfg{};
		cfg.name	   = "Core_SphereRenderer";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/shaders/core/spherePoint.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/shaders/core/spherePoint.frag";
		cfg.drawImage	   = drawImage;
		cfg.pickImage	   = pickImage;
		cfg.depthImage	   = depthImage;
		cfg.depthTest = cfg.depthWrite = true;
		cfg.descriptors		       = {
			   { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( buffers[ activeSlot ].buffer ); } } };
		pipelines->add( cfg );
	}
	void ensureCapacity( uint32_t slot, uint32_t n ) {
		if ( n <= capacities[ slot ] && buffers[ slot ].buffer != VK_NULL_HANDLE ) return;
		uint32_t nc = std::max( 64u, capacities[ slot ] );
		while ( nc < n )
			nc *= 2u;
		if ( buffers[ slot ].buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( buffers[ slot ] );
		buffers[ slot ]	   = vkCtx->createBuffer( size_t( nc ) * sizeof( spherePoint_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
							  VMA_MEMORY_USAGE_CPU_TO_GPU, "Core_SphereBuffer" );
		capacities[ slot ] = nc;
	}
	void beginFrame() {
		stagedPts.clear();
		count = 0;
	}
	std::pair< uint32_t, uint32_t > append( std::span< const spherePoint_t > pts ) {
		uint32_t first = uint32_t( stagedPts.size() );
		uint32_t cnt   = uint32_t( pts.size() );
		stagedPts.insert( stagedPts.end(), pts.begin(), pts.end() );
		return { first, cnt };
	}
	void flush( uint64_t frame = 0 ) {
		activeSlot = uint32_t( frame % FRAME_OVERLAP );
		count	   = uint32_t( stagedPts.size() );
		if ( !count ) return;
		ensureCapacity( activeSlot, count );
		std::memcpy( buffers[ activeSlot ].info.pMappedData, stagedPts.data(), size_t( count ) * sizeof( spherePoint_t ) );
		if ( auto* p = pipelines->get( "Core_SphereRenderer" ); p && !p->descriptors.empty() )
			p->descriptors[ 0 ].size = size_t( count ) * sizeof( spherePoint_t );
	}
	void upload( std::span< const spherePoint_t > pts ) {
		beginFrame();
		append( pts );
		flush( vkCtx ? vkCtx->frameNumber : 0 );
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
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s ) {
			if ( vkCtx && buffers[ s ].buffer ) {
				vkCtx->destroyBuffer( buffers[ s ] );
				buffers[ s ] = {};
			}
			capacities[ s ] = 0;
		}
		count = 0;
		stagedPts.clear();
	}
};
#endif
