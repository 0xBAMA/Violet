#ifndef CAPSULERENDERER_H
#define CAPSULERENDERER_H

#include "vk/pipelineManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cstring>
#include <span>

struct capsuleParam_t {
	glm::vec4 aRadius;    // xyz = pointA, w = radius
	glm::vec4 bPick;      // xyz = pointB, w = floatBits(pickId)
	glm::vec4 colorAlpha; // rgb = colorA, a = radiusB
	glm::vec4 colorB;     // rgb = colorB
	static float encodePick( uint32_t id ) {
		float f = 0.0f;
		std::memcpy( &f, &id, sizeof( uint32_t ) );
		return f;
	}
};

struct capsuleRenderer_t {
	vulkanContext_t* vkCtx	     = nullptr;
	pipelineManager_t* pipelines = nullptr;
	allocatedImage_t* drawImage  = nullptr;
	allocatedImage_t* depthImage = nullptr;
	allocatedImage_t* pickImage  = nullptr;

	allocatedBuffer_t paramBuffer{};
	allocatedBuffer_t transformBuffer{};
	uint32_t capacity = 0;
	uint32_t count	  = 0;

	void init( vulkanContext_t* ctx, pipelineManager_t* pm, allocatedImage_t* c, allocatedImage_t* d, allocatedImage_t* pImg = nullptr,
		   uint32_t cap = 1024 ) {
		vkCtx	   = ctx;
		pipelines  = pm;
		drawImage  = c;
		depthImage = d;
		pickImage  = pImg;
		ensureCapacity( std::max( 64u, cap ) );

		computeConfig_t bCfg{};
		bCfg.name	 = "Core_CapsuleBounds";
		bCfg.shaderPath	 = PROJECT_ROOT_DIR "/shaders/core/capsuleBounds.comp";
		bCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( paramBuffer.buffer ); } },
				     { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( transformBuffer.buffer ); } } };
		VkBufferMemoryBarrier2 tb{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
		tb.srcStageMask	    = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		tb.srcAccessMask    = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
		tb.dstStageMask	    = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
		tb.dstAccessMask    = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
		tb.size		    = VK_WHOLE_SIZE;
		bCfg.bufferBarriers = { tb };
		pipelines->add( bCfg );

		rasterConfig_t rCfg{};
		rCfg.name	    = "Core_CapsuleBox";
		rCfg.shaderPathVert = PROJECT_ROOT_DIR "/shaders/core/capsuleBox.vert";
		rCfg.shaderPathFrag = PROJECT_ROOT_DIR "/shaders/core/capsuleBox.frag";
		rCfg.drawImage	    = drawImage;
		rCfg.pickImage	    = pickImage;
		rCfg.depthImage	    = depthImage;
		rCfg.topology	    = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		rCfg.blendMode	    = blendMode_t::ALPHA;
		rCfg.depthTest	    = true;
		rCfg.depthWrite	    = true;
		rCfg.descriptors    = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( paramBuffer.buffer ); } },
					{ 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( transformBuffer.buffer ); } } };
		pipelines->add( rCfg );
	}

	void ensureCapacity( uint32_t n ) {
		if ( n <= capacity && paramBuffer.buffer != VK_NULL_HANDLE ) return;
		uint32_t nc = std::max( 256u, capacity );
		while ( nc < n )
			nc *= 2u;
		if ( paramBuffer.buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( paramBuffer );
		if ( transformBuffer.buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( transformBuffer );
		paramBuffer	= vkCtx->createBuffer( size_t( nc ) * sizeof( capsuleParam_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
						       VMA_MEMORY_USAGE_CPU_TO_GPU, "Core_CapsuleParams" );
		transformBuffer = vkCtx->createBuffer( size_t( nc ) * sizeof( glm::mat4 ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
						       VMA_MEMORY_USAGE_GPU_ONLY, "Core_CapsuleTransforms" );
		capacity	= nc;
	}

	void upload( std::span< const capsuleParam_t > caps ) {
		count = uint32_t( caps.size() );
		if ( !count ) return;
		ensureCapacity( count );
		std::memcpy( paramBuffer.info.pMappedData, caps.data(), size_t( count ) * sizeof( capsuleParam_t ) );
		const size_t pBytes = size_t( count ) * sizeof( capsuleParam_t );
		const size_t tBytes = size_t( count ) * sizeof( glm::mat4 );
		if ( auto* bp = pipelines->get( "Core_CapsuleBounds" ); bp && bp->descriptors.size() >= 2 ) {
			bp->descriptors[ 0 ].size = pBytes;
			bp->descriptors[ 1 ].size = tBytes;
			if ( !bp->bufferBarriers.empty() ) bp->bufferBarriers[ 0 ].buffer = transformBuffer.buffer;
		}
		if ( auto* rp = pipelines->get( "Core_CapsuleBox" ); rp && rp->descriptors.size() >= 2 ) {
			rp->descriptors[ 0 ].size = pBytes;
			rp->descriptors[ 1 ].size = tBytes;
		}
	}

	void render( VkCommandBuffer cmd, descriptorAllocator_t& alloc, VkExtent2D ext, uint32_t seed, uint32_t frame, float dofAperture = 0.0f,
		     float dofFocusZ = 0.0f ) {
		if ( !count ) return;
		if ( auto* bp = pipelines->get( "Core_CapsuleBounds" ) ) {
			bp->pushConstants.param0 = count;
			bp->computeCfg.dispatch	 = [ n = ( count + 63u ) / 64u ]( VkCommandBuffer c ) { vkCmdDispatch( c, n, 1, 1 ); };
			bp->invoke( cmd, vkCtx->device, alloc, seed, frame );
		}
		if ( auto* rp = pipelines->get( "Core_CapsuleBox" ) ) {
			rp->pushConstants.param0 = ( ext.width & 0xFFFFu ) | ( ( ext.height & 0xFFFFu ) << 16u );
			uint32_t apU16		 = uint32_t( std::clamp( dofAperture / 0.25f, 0.0f, 1.0f ) * 65535.0f );
			uint32_t fzU16		 = uint32_t( std::clamp( ( dofFocusZ + 1.0f ) * 0.5f, 0.0f, 1.0f ) * 65535.0f );
			rp->pushConstants.param1 = apU16 | ( fzU16 << 16u );
			rp->rasterCfg.dispatch	 = [ n = count * 36u ]( VkCommandBuffer c ) { vkCmdDraw( c, n, 1, 0, 0 ); };
			rp->invoke( cmd, vkCtx->device, alloc, seed, frame );
		}
	}

	void shutdown() {
		if ( vkCtx && paramBuffer.buffer ) {
			vkCtx->destroyBuffer( paramBuffer );
			paramBuffer = {};
		}
		if ( vkCtx && transformBuffer.buffer ) {
			vkCtx->destroyBuffer( transformBuffer );
			transformBuffer = {};
		}
		capacity = count = 0;
	}
};

#endif