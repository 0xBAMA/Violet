#ifndef ADAMUPSAMPLER_H
#define ADAMUPSAMPLER_H

#include "vk/bindlessRegistry.h"
#include "vk/pipelineManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cstdint>

struct adamUpsampler_t {
	vulkanContext_t* vkCtx	     = nullptr;
	pipelineManager_t* pipelines = nullptr;
	bindlessRegistry_t* bindless = nullptr;
	allocatedImage_t* drawImage  = nullptr;

	allocatedImage_t tallyR{};
	allocatedImage_t tallyG{};
	allocatedImage_t tallyB{};
	allocatedImage_t tallyCount{};
	allocatedImage_t pyramidTex{};
	uint32_t pyramidBindlessId = bindless::INVALID_HANDLE;
	uint32_t currentWidth	   = 0;
	uint32_t currentHeight	   = 0;
	uint64_t accumulatedRays   = 0;

	void init( vulkanContext_t* ctx, pipelineManager_t* pm, bindlessRegistry_t* reg, allocatedImage_t* targetImg ) {
		vkCtx	  = ctx;
		pipelines = pm;
		bindless  = reg;
		drawImage = targetImg;

		computeConfig_t copyCfg{};
		copyCfg.name	    = "Core_AdamCopy";
		copyCfg.shaderPath  = PROJECT_ROOT_DIR "/shaders/core/adamCopy.comp";
		copyCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &tallyR ); } },
					{ 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &tallyG ); } },
					{ 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &tallyB ); } },
					{ 3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &tallyCount ); } },
					{ 4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &pyramidTex, 0 ); } },
					{ 5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( drawImage ); } } };
		pipelines->add( copyCfg );

		computeConfig_t sweepCfg{};
		sweepCfg.name	     = "Core_AdamSweep";
		sweepCfg.shaderPath  = PROJECT_ROOT_DIR "/shaders/core/adamSweep.comp";
		sweepCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, []() { return resource_t(); } },
					 { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, []() { return resource_t(); } } };
		pipelines->add( sweepCfg );

		computeConfig_t presentCfg{};
		presentCfg.name	       = "Core_AdamPresent";
		presentCfg.shaderPath  = PROJECT_ROOT_DIR "/shaders/core/adamPresent.comp";
		presentCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( drawImage ); } } };
		pipelines->add( presentCfg );
	}
	bool ensureSize( uint32_t width, uint32_t height ) {
		if ( width == 0 || height == 0 ) return ( false );
		if ( currentWidth == width && currentHeight == height && pyramidTex.image != VK_NULL_HANDLE ) return ( false );
		vkDeviceWaitIdle( vkCtx->device );
		destroyImages();
		currentWidth  = width;
		currentHeight = height;
		uint32_t pot  = 1u;
		while ( pot < std::max( width, height ) )
			pot <<= 1u;

		tallyR	   = vkCtx->createImage( { width, height, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT, "Core_AdamR" );
		tallyG	   = vkCtx->createImage( { width, height, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT, "Core_AdamG" );
		tallyB	   = vkCtx->createImage( { width, height, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT, "Core_AdamB" );
		tallyCount = vkCtx->createImage( { width, height, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT, "Core_AdamCount" );
		pyramidTex = vkCtx->createImage( { pot, pot, 1 }, VK_FORMAT_R32G32B32A32_SFLOAT,
						 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "Core_AdamPyramid", true );
		if ( bindless ) pyramidBindlessId = bindless->registerSampledImage( pyramidTex.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		accumulatedRays = 0;
		return ( true );
	}

	void reset( VkCommandBuffer cmd, descriptorAllocator_t& alloc, uint32_t seed, uint32_t frame ) {
		accumulatedRays = 0;
		auto* copyPipe	= pipelines->get( "Core_AdamCopy" );
		if ( !copyPipe || pyramidTex.image == VK_NULL_HANDLE ) return;
		uint32_t sizePack	       = ( currentWidth & 0xFFFFu ) | ( ( currentHeight & 0xFFFFu ) << 16u );
		copyPipe->pushConstants.param0 = 1u;
		copyPipe->pushConstants.param1 = sizePack;
		copyPipe->computeCfg.dispatch  = [ dim = pyramidTex.extent.width ]( VkCommandBuffer c ) {
			 vkCmdDispatch( c, ( dim + 15u ) / 16u, ( dim + 15u ) / 16u, 1u );
		};
		copyPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
	}

	void resolve( VkCommandBuffer cmd, descriptorAllocator_t& alloc, uint32_t seed, uint32_t frame, uint32_t raysAdded, int denoiseMipDepth,
		      bool useBilinear ) {
		accumulatedRays += uint64_t( raysAdded );
		auto* copyPipe	  = pipelines->get( "Core_AdamCopy" );
		auto* sweepPipe	  = pipelines->get( "Core_AdamSweep" );
		auto* presentPipe = pipelines->get( "Core_AdamPresent" );
		if ( !copyPipe || !sweepPipe || !presentPipe || pyramidTex.image == VK_NULL_HANDLE ) return;

		bool converged	       = ( accumulatedRays >= uint64_t( double( currentWidth ) * double( currentHeight ) * 4.61 ) );
		uint32_t maxPyramidMip = ( pyramidTex.numMips > 0u ) ? ( pyramidTex.numMips - 1u ) : 0u;
		uint32_t minMip	       = std::min( uint32_t( std::clamp( denoiseMipDepth, 0, 4 ) ), maxPyramidMip );
		uint32_t activeMips    = converged ? minMip : maxPyramidMip;
		uint32_t sizePack      = ( currentWidth & 0xFFFFu ) | ( ( currentHeight & 0xFFFFu ) << 16u );

		copyPipe->pushConstants.param0 = ( converged && activeMips == 0u ) ? 2u : 0u;
		copyPipe->pushConstants.param1 = sizePack;
		copyPipe->computeCfg.dispatch  = [ dim = pyramidTex.extent.width ]( VkCommandBuffer c ) {
			 vkCmdDispatch( c, ( dim + 15u ) / 16u, ( dim + 15u ) / 16u, 1u );
		};
		copyPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );

		if ( !converged || activeMips > 0u ) {
			uint32_t mipWidth = pyramidTex.extent.width;
			for ( uint32_t mip = 0; mip < activeMips; ++mip ) {
				vk::syncImage( cmd, pyramidTex, VK_IMAGE_LAYOUT_GENERAL );
				sweepPipe->descriptors[ 0 ].get = [ this, mip ]() { return resource_t( &pyramidTex, mip ); };
				sweepPipe->descriptors[ 1 ].get = [ this, mip ]() { return resource_t( &pyramidTex, mip + 1u ); };
				sweepPipe->computeCfg.dispatch	= [ dim = std::max( 1u, mipWidth / 2u ) ]( VkCommandBuffer c ) {
					 vkCmdDispatch( c, ( dim + 15u ) / 16u, ( dim + 15u ) / 16u, 1u );
				};
				sweepPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
				mipWidth /= 2u;
			}
			VkImageMemoryBarrier2 sampleBarrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
			sampleBarrier.srcStageMask     = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
			sampleBarrier.srcAccessMask    = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
			sampleBarrier.dstStageMask     = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
			sampleBarrier.dstAccessMask    = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
			sampleBarrier.oldLayout	       = VK_IMAGE_LAYOUT_GENERAL;
			sampleBarrier.newLayout	       = VK_IMAGE_LAYOUT_GENERAL;
			sampleBarrier.image	       = pyramidTex.image;
			sampleBarrier.subresourceRange = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
			VkDependencyInfo depInfo{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
			depInfo.imageMemoryBarrierCount = 1;
			depInfo.pImageMemoryBarriers	= &sampleBarrier;
			vkCmdPipelineBarrier2( cmd, &depInfo );

			uint32_t bilinearBit		  = useBilinear ? 1u : 0u;
			presentPipe->pushConstants.param0 = ( pyramidBindlessId & 0xFFFFu ) | ( ( minMip & 0xFFu ) << 16u ) | ( bilinearBit << 24u );
			presentPipe->pushConstants.param1 = sizePack;
			presentPipe->computeCfg.dispatch  = [ w = currentWidth, h = currentHeight ]( VkCommandBuffer c ) {
				 vkCmdDispatch( c, ( w + 15u ) / 16u, ( h + 15u ) / 16u, 1u );
			};
			presentPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
		}
	}

	void destroyImages() {
		if ( pyramidBindlessId != bindless::INVALID_HANDLE && bindless ) {
			bindless->unregisterSampledImage( pyramidBindlessId );
			pyramidBindlessId = bindless::INVALID_HANDLE;
		}
		for ( auto* img : { &tallyR, &tallyG, &tallyB, &tallyCount, &pyramidTex } ) {
			if ( vkCtx && img->image != VK_NULL_HANDLE ) {
				vkCtx->destroyImage( *img );
				*img = {};
			}
		}
		currentWidth = currentHeight = 0;
	}

	void shutdown() { destroyImages(); }
};

#endif
