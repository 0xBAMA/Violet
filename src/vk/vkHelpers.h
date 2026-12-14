// =============================================================================
// vkHelpers.h - Consolidated Vulkan Struct Builders & Image Operations
//   - Replaces scattered vkinit and vkutil headers with unified vk:: helpers
//   - Automatic color vs. depth aspect detection on image transitions
//   - Supports both TRANSFER and GENERAL image blits plus integer-safe mipmaps
//   - Clean 2D and 3D image/view creation descriptors
// =============================================================================
#ifndef VKHELPERS_H
#define VKHELPERS_H

#include "vkTypes.h"
#include <algorithm>
#include <cmath>

namespace vk {

inline VkCommandPoolCreateInfo commandPoolInfo( uint32_t queueFamily, VkCommandPoolCreateFlags flags = 0 ) {
	return { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, flags, queueFamily };
}

inline VkCommandBufferAllocateInfo commandBufferAllocInfo( VkCommandPool pool, uint32_t count = 1 ) {
	return { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, count };
}

inline VkCommandBufferBeginInfo commandBufferBeginInfo( VkCommandBufferUsageFlags flags = 0 ) {
	return { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, flags, nullptr };
}

inline VkFenceCreateInfo fenceInfo( VkFenceCreateFlags flags = 0 ) {
	return { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, flags };
}

inline VkSemaphoreCreateInfo semaphoreInfo( VkSemaphoreCreateFlags flags = 0 ) {
	return { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, flags };
}

inline VkSemaphoreSubmitInfo semaphoreSubmitInfo( VkPipelineStageFlags2 stageMask, uint64_t value, VkSemaphore semaphore ) {
	VkSemaphoreSubmitInfo info{ VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO };
	info.semaphore	 = semaphore;
	info.value	 = value;
	info.stageMask	 = stageMask;
	info.deviceIndex = 0;
	return ( info );
}
inline VkSemaphoreSubmitInfo semaphoreSubmitInfo( VkPipelineStageFlags2 stageMask, VkSemaphore sem ) {
	return { VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, sem, 1, stageMask, 0 };
}

inline VkCommandBufferSubmitInfo commandBufferSubmitInfo( VkCommandBuffer cmd ) {
	return { VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, nullptr, cmd, 0 };
}

inline VkSubmitInfo2 submitInfo( VkCommandBufferSubmitInfo* cmd, VkSemaphoreSubmitInfo* signal, VkSemaphoreSubmitInfo* wait ) {
	VkSubmitInfo2 info	      = { VK_STRUCTURE_TYPE_SUBMIT_INFO_2 };
	info.waitSemaphoreInfoCount   = wait ? 1 : 0;
	info.pWaitSemaphoreInfos      = wait;
	info.commandBufferInfoCount   = 1;
	info.pCommandBufferInfos      = cmd;
	info.signalSemaphoreInfoCount = signal ? 1 : 0;
	info.pSignalSemaphoreInfos    = signal;
	return ( info );
}

inline VkImageSubresourceRange subresourceRange( VkImageAspectFlags aspect ) {
	return { aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
}

inline VkImageCreateInfo imageCreateInfo( VkFormat format, VkImageUsageFlags usage, VkExtent3D extent ) {
	VkImageCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
	info.imageType	       = ( extent.depth > 1 ) ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
	info.format	       = format;
	info.extent	       = extent;
	info.mipLevels	       = 1;
	info.arrayLayers       = 1;
	info.samples	       = VK_SAMPLE_COUNT_1_BIT;
	info.tiling	       = VK_IMAGE_TILING_OPTIMAL;
	info.usage	       = usage;
	return ( info );
}

inline VkImageViewCreateInfo imageViewCreateInfo( VkFormat format, VkImage image, VkImageAspectFlags aspect, bool is3D = false ) {
	VkImageViewCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
	info.image		   = image;
	info.viewType		   = is3D ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
	info.format		   = format;
	info.subresourceRange	   = { aspect, 0, 1, 0, 1 };
	return ( info );
}

inline VkRenderingAttachmentInfo attachmentInfo( VkImageView view, VkClearValue* clear,
						 VkImageLayout layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ) {
	VkRenderingAttachmentInfo att = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
	att.imageView		      = view;
	att.imageLayout		      = layout;
	att.loadOp		      = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
	att.storeOp		      = VK_ATTACHMENT_STORE_OP_STORE;
	if ( clear ) att.clearValue = *clear;
	return ( att );
}

inline VkRenderingInfo renderingInfo( VkExtent2D extent, VkRenderingAttachmentInfo* color, VkRenderingAttachmentInfo* depth = nullptr ) {
	VkRenderingInfo info	  = { VK_STRUCTURE_TYPE_RENDERING_INFO };
	info.renderArea		  = { { 0, 0 }, extent };
	info.layerCount		  = 1;
	info.colorAttachmentCount = color ? 1 : 0;
	info.pColorAttachments	  = color;
	info.pDepthAttachment	  = depth;
	return ( info );
}

inline void transitionImage( VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout, bool isDepth = false ) {
	VkImageAspectFlags aspect =
	    ( isDepth || newLayout == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL || newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL ||
	      newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL )
		? VK_IMAGE_ASPECT_DEPTH_BIT
		: VK_IMAGE_ASPECT_COLOR_BIT;
	VkImageMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
	barrier.srcStageMask	      = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.srcAccessMask	      = VK_ACCESS_2_MEMORY_WRITE_BIT;
	barrier.dstStageMask	      = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.dstAccessMask	      = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
	barrier.oldLayout	      = oldLayout;
	barrier.newLayout	      = newLayout;
	barrier.subresourceRange      = subresourceRange( aspect );
	barrier.image		      = image;

	VkDependencyInfo dep	    = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
	dep.imageMemoryBarrierCount = 1;
	dep.pImageMemoryBarriers    = &barrier;
	vkCmdPipelineBarrier2( cmd, &dep );
}

inline void transitionImage( VkCommandBuffer cmd, allocatedImage_t& img, VkImageLayout newLayout, bool isDepth = false ) {
	if ( img.layout == newLayout ) return;
	transitionImage( cmd, img.image, img.layout, newLayout, isDepth );
	img.layout = newLayout;
}

inline void syncImage( VkCommandBuffer cmd, allocatedImage_t& img, VkImageLayout newLayout, bool isDepth = false ) {
	if ( img.image == VK_NULL_HANDLE ) return;
	if ( img.layout != newLayout ) {
		transitionImage( cmd, img.image, img.layout, newLayout, isDepth );
		img.layout = newLayout;
		return;
	}

	VkImageAspectFlags aspect =
	    ( isDepth || newLayout == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL || newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL )
		? VK_IMAGE_ASPECT_DEPTH_BIT
		: VK_IMAGE_ASPECT_COLOR_BIT;

	VkImageMemoryBarrier2 barrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
	barrier.oldLayout	 = newLayout;
	barrier.newLayout	 = newLayout;
	barrier.subresourceRange = subresourceRange( aspect );
	barrier.image		 = img.image;

	if ( newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ) {
		barrier.srcStageMask  = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
		barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
		barrier.dstStageMask  = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
		barrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
	} else if ( newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL || newLayout == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL ) {
		barrier.srcStageMask  = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
		barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
		barrier.dstStageMask  = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
		barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	} else if ( newLayout == VK_IMAGE_LAYOUT_GENERAL ) {
		barrier.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		barrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
		barrier.dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		barrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
	} else {
		barrier.srcStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
		barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
		barrier.dstStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
		barrier.dstAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
	}

	VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
	dep.imageMemoryBarrierCount = 1;
	dep.pImageMemoryBarriers    = &barrier;
	vkCmdPipelineBarrier2( cmd, &dep );
}

inline void copyImage( VkCommandBuffer cmd, VkImage src, VkImage dst, VkExtent2D srcSize, VkExtent2D dstSize,
		       VkImageLayout srcLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VkImageLayout dstLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		       VkFilter filter = VK_FILTER_LINEAR ) {
	VkImageBlit2 region    = { VK_STRUCTURE_TYPE_IMAGE_BLIT_2 };
	region.srcOffsets[ 1 ] = { int32_t( srcSize.width ), int32_t( srcSize.height ), 1 };
	region.dstOffsets[ 1 ] = { int32_t( dstSize.width ), int32_t( dstSize.height ), 1 };
	region.srcSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
	region.dstSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };

	VkBlitImageInfo2 info = { VK_STRUCTURE_TYPE_BLIT_IMAGE_INFO_2 };
	info.srcImage	      = src;
	info.srcImageLayout   = srcLayout;
	info.dstImage	      = dst;
	info.dstImageLayout   = dstLayout;
	info.filter	      = filter;
	info.regionCount      = 1;
	info.pRegions	      = &region;
	vkCmdBlitImage2( cmd, &info );
}

inline void generateMipmaps( VkCommandBuffer cmd, VkImage image, VkExtent2D size, VkFormat format ) {
	const int mipLevels  = int( std::floor( std::log2( std::max( size.width, size.height ) ) ) ) + 1;
	const bool isInteger = ( format == VK_FORMAT_R32_UINT || format == VK_FORMAT_R32_SINT || format == VK_FORMAT_R8_UINT );

	for ( int mip = 0; mip < mipLevels; ++mip ) {
		VkImageMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
		barrier.srcStageMask	      = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
		barrier.srcAccessMask	      = VK_ACCESS_2_MEMORY_WRITE_BIT;
		barrier.dstStageMask	      = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
		barrier.dstAccessMask	      = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
		barrier.oldLayout	      = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		barrier.newLayout	      = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		barrier.subresourceRange      = { VK_IMAGE_ASPECT_COLOR_BIT, uint32_t( mip ), 1, 0, 1 };
		barrier.image		      = image;

		VkDependencyInfo dep	    = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
		dep.imageMemoryBarrierCount = 1;
		dep.pImageMemoryBarriers    = &barrier;
		vkCmdPipelineBarrier2( cmd, &dep );

		if ( mip < mipLevels - 1 ) {
			VkExtent2D halfSize{ std::max( 1u, size.width / 2 ), std::max( 1u, size.height / 2 ) };
			VkImageBlit2 blitRegion{};
			blitRegion.sType	   = VK_STRUCTURE_TYPE_IMAGE_BLIT_2;
			blitRegion.srcOffsets[ 1 ] = { int32_t( size.width ), int32_t( size.height ), 1 };
			blitRegion.dstOffsets[ 1 ] = { int32_t( halfSize.width ), int32_t( halfSize.height ), 1 };
			blitRegion.srcSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, uint32_t( mip ), 0, 1 };
			blitRegion.dstSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, uint32_t( mip + 1 ), 0, 1 };

			VkBlitImageInfo2 blitInfo{ VK_STRUCTURE_TYPE_BLIT_IMAGE_INFO_2 };
			blitInfo.srcImage	= image;
			blitInfo.srcImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
			blitInfo.dstImage	= image;
			blitInfo.dstImageLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			blitInfo.filter		= isInteger ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
			blitInfo.regionCount	= 1;
			blitInfo.pRegions	= &blitRegion;
			vkCmdBlitImage2( cmd, &blitInfo );
			size = halfSize;
		}
	}

	VkImageMemoryBarrier2 finalBarrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
	finalBarrier.srcStageMask	   = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	finalBarrier.srcAccessMask	   = VK_ACCESS_2_MEMORY_WRITE_BIT;
	finalBarrier.dstStageMask	   = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	finalBarrier.dstAccessMask	   = VK_ACCESS_2_MEMORY_READ_BIT;
	finalBarrier.oldLayout		   = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	finalBarrier.newLayout		   = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	finalBarrier.subresourceRange	   = { VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t( mipLevels ), 0, 1 };
	finalBarrier.image		   = image;

	VkDependencyInfo dep	    = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
	dep.imageMemoryBarrierCount = 1;
	dep.pImageMemoryBarriers    = &finalBarrier;
	vkCmdPipelineBarrier2( cmd, &dep );
}

} // namespace vk

#endif
