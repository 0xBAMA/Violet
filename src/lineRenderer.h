#ifndef LINERENDERER_H
#define LINERENDERER_H
#include "vk/pipelineManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

struct lineVert_t {
	glm::vec4 pos;
	glm::vec4 color;
	static float encodePick( uint32_t id ) {
		float f = 0.0f;
		std::memcpy( &f, &id, sizeof( uint32_t ) );
		return f;
	}
};

struct lineRenderer_t {
	vulkanContext_t* vkCtx	     = nullptr;
	pipelineManager_t* pipelines = nullptr;
	allocatedImage_t* drawImage  = nullptr;
	allocatedImage_t* depthImage = nullptr;
	allocatedImage_t* pickImage  = nullptr;
	allocatedBuffer_t buffers[ FRAME_OVERLAP ]{};
	uint32_t capacities[ FRAME_OVERLAP ]{};
	uint32_t activeSlot  = 0;
	uint32_t vertexCount = 0;
	std::vector< lineVert_t > stagedVerts;

	void init( vulkanContext_t* ctx, pipelineManager_t* pm, allocatedImage_t* c, allocatedImage_t* d, allocatedImage_t* pImg = nullptr,
		   uint32_t cap = 4096 ) {
		vkCtx	   = ctx;
		pipelines  = pm;
		drawImage  = c;
		depthImage = d;
		pickImage  = pImg;
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s )
			ensureCapacity( s, std::max( 2u, cap ) );
		rasterConfig_t cfg{};
		cfg.name	   = "Core_LineRenderer";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/shaders/core/lineList.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/shaders/core/lineList.frag";
		cfg.drawImage	   = drawImage;
		cfg.pickImage	   = pickImage;
		cfg.depthImage	   = depthImage;
		cfg.topology	   = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
		cfg.blendMode	   = blendMode_t::ALPHA;
		cfg.depthTest = cfg.depthWrite = true;
		cfg.descriptors		       = {
			   { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( buffers[ activeSlot ].buffer ); } } };
		pipelines->add( cfg );
	}
	void ensureCapacity( uint32_t slot, uint32_t n ) {
		if ( n <= capacities[ slot ] && buffers[ slot ].buffer != VK_NULL_HANDLE ) return;
		uint32_t nc = std::max( 256u, capacities[ slot ] );
		while ( nc < n )
			nc *= 2u;
		if ( buffers[ slot ].buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( buffers[ slot ] );
		buffers[ slot ]	   = vkCtx->createBuffer( size_t( nc ) * sizeof( lineVert_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
							  VMA_MEMORY_USAGE_CPU_TO_GPU, "Core_LineBuffer" );
		capacities[ slot ] = nc;
	}
	void beginFrame() {
		stagedVerts.clear();
		vertexCount = 0;
	}
	std::pair< uint32_t, uint32_t > append( std::span< const lineVert_t > verts ) {
		uint32_t first = uint32_t( stagedVerts.size() );
		uint32_t cnt   = uint32_t( verts.size() );
		stagedVerts.insert( stagedVerts.end(), verts.begin(), verts.end() );
		return { first, cnt };
	}
	void flush( uint64_t frame = 0 ) {
		activeSlot  = uint32_t( frame % FRAME_OVERLAP );
		vertexCount = uint32_t( stagedVerts.size() );
		if ( !vertexCount ) return;
		ensureCapacity( activeSlot, vertexCount );
		std::memcpy( buffers[ activeSlot ].info.pMappedData, stagedVerts.data(), size_t( vertexCount ) * sizeof( lineVert_t ) );
		if ( auto* p = pipelines->get( "Core_LineRenderer" ); p && !p->descriptors.empty() )
			p->descriptors[ 0 ].size = size_t( vertexCount ) * sizeof( lineVert_t );
	}
	void upload( std::span< const lineVert_t > verts ) {
		beginFrame();
		append( verts );
		flush( vkCtx ? vkCtx->frameNumber : 0 );
	}
	void render( VkCommandBuffer cmd, descriptorAllocator_t& alloc, VkExtent2D ext, uint32_t seed, uint32_t frame ) {
		if ( vertexCount < 2 ) return;
		if ( auto* p = pipelines->get( "Core_LineRenderer" ) ) {
			p->pushConstants.param0 = ext.width;
			p->pushConstants.param1 = ext.height;
			p->rasterCfg.dispatch	= [ n = vertexCount ]( VkCommandBuffer c ) { vkCmdDraw( c, n, 1, 0, 0 ); };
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
		vertexCount = 0;
		stagedVerts.clear();
	}
};
#endif
