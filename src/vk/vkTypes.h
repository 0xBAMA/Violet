// =============================================================================
// vkTypes.h - Core Vulkan Types, VMA Allocations & Deletion Queue
//   - Unified volk, Vulkan Memory Allocator (VMA), and GLM includes
//   - VK_CHECK error reporting macro via fmt
//   - RAII-friendly deletionQueue_t for deterministic reverse-order cleanup
//   - allocatedBuffer_t (with device address) and allocatedImage_t (with mip views)
//   - Debug object naming helper (setDebugName) for RenderDoc / validation layers
// =============================================================================
#ifndef VKTYPES_H
#define VKTYPES_H

#define VK_NO_PROTOTYPES
#include <cstdlib>
#include <deque>
#include <fmt/format.h>
#include <functional>
#include <glm/glm.hpp>
#include <vk_mem_alloc.h>
#include <volk.h>

#define VK_CHECK( x )                                                                                                                                \
	do {                                                                                                                                         \
		VkResult err = ( x );                                                                                                                \
		if ( err != VK_SUCCESS ) {                                                                                                           \
			fmt::print( stderr, "Vulkan error: {} at {}:{}\n", int( err ), __FILE__, __LINE__ );                                         \
			std::abort();                                                                                                                \
		}                                                                                                                                    \
	} while ( 0 )

struct deletionQueue_t {
	std::deque< std::function< void() > > deletors;

	void push( std::function< void() >&& fn ) { deletors.push_back( std::move( fn ) ); }

	void flush() {
		for ( auto it = deletors.rbegin(); it != deletors.rend(); ++it )
			( *it )();
		deletors.clear();
	}
};

struct allocatedBuffer_t {
	VkBuffer buffer		   = VK_NULL_HANDLE;
	VmaAllocation allocation   = VK_NULL_HANDLE;
	VmaAllocationInfo info	   = {};
	VkDeviceAddress deviceAddr = 0;
};

struct allocatedImage_t {
	VkImage image		    = VK_NULL_HANDLE;
	VkImageView imageView[ 16 ] = { VK_NULL_HANDLE };
	VmaAllocation allocation    = VK_NULL_HANDLE;
	VkExtent3D extent	    = { 0, 0, 0 };
	VkFormat format		    = VK_FORMAT_UNDEFINED;
	uint32_t numMips	    = 1;
	VkImageLayout layout	    = VK_IMAGE_LAYOUT_UNDEFINED;
};

inline void setDebugName( VkDevice device, VkObjectType type, uint64_t handle, const char* name ) {
	if ( !vkSetDebugUtilsObjectNameEXT || !name || !*name ) return;
	VkDebugUtilsObjectNameInfoEXT info = { VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT };
	info.objectType			   = type;
	info.objectHandle		   = handle;
	info.pObjectName		   = name;
	vkSetDebugUtilsObjectNameEXT( device, &info );
}

#endif
