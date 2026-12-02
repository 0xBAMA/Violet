// =============================================================================
// vulkanContext.h - Core Vulkan 1.3 Device, Swapchain, VMA & Frame Sync
//   - Initializes volk, vk-bootstrap instance/device, and VMA allocator
//   - Enables Vulkan 1.3 dynamicRendering, synchronization2, and timelineSemaphores
//   - Manages swapchain creation, resizing, and per-frame command/descriptor pools
//   - Provides createBuffer, createImage, uploadImage, and immediateSubmit helpers
// =============================================================================
#ifndef VULKANCONTEXT_H
#define VULKANCONTEXT_H

#include "vkHelpers.h"
#include "vkDescriptors.h"
#include "../consoleUI.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <VkBootstrap.h>
#include <vector>
#include <cstring>

constexpr uint32_t FRAME_OVERLAP = 2;

struct frameData_t {
	VkSemaphore swapchainSemaphore = VK_NULL_HANDLE;
	VkCommandPool commandPool        = VK_NULL_HANDLE;
	VkCommandBuffer mainCmd          = VK_NULL_HANDLE;
	descriptorAllocator_t descriptors;
	deletionQueue_t deletionQueue;
};

struct vulkanContext_t {
	VkInstance instance                     = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
	VkPhysicalDevice physicalDevice         = VK_NULL_HANDLE;
	VkDevice device                         = VK_NULL_HANDLE;
	VkSurfaceKHR surface                    = VK_NULL_HANDLE;
	VmaAllocator allocator                  = VK_NULL_HANDLE;

	VkQueue graphicsQueue            = VK_NULL_HANDLE;
	uint32_t graphicsQueueFamily     = 0;
	float timestampPeriod            = 1.0f;

	VkSwapchainKHR swapchain         = VK_NULL_HANDLE;
	VkFormat swapchainFormat         = VK_FORMAT_B8G8R8A8_UNORM;
	VkExtent2D swapchainExtent       = { 0, 0 };
	std::vector< VkImage > swapchainImages;
	std::vector< VkImageView > swapchainViews;
	std::vector< VkSemaphore > presentSemaphores;

	frameData_t frames[ FRAME_OVERLAP ];
	vk::timelineSemaphore_t frameTimeline;
	uint64_t frameNumber = 0;

	VkFence immediateFence         = VK_NULL_HANDLE;
	VkCommandPool immediatePool    = VK_NULL_HANDLE;
	VkCommandBuffer immediateCmd   = VK_NULL_HANDLE;
	deletionQueue_t mainDeletionQueue;

	frameData_t& currentFrame() { return ( frames[ frameNumber % FRAME_OVERLAP ] ); }

void logAvailablePhysicalDevices() const {
uint32_t deviceCount = 0;
vkEnumeratePhysicalDevices( instance, &deviceCount, nullptr );
if ( deviceCount == 0 ) {
fmt::print( stderr, "  [Vulkan] No physical devices found!\n" );
return;
}
std::vector< VkPhysicalDevice > devices( deviceCount );
vkEnumeratePhysicalDevices( instance, &deviceCount, devices.data() );
fmt::print( "{}\n", cui::buildField( "System GPUs", fmt::format( "{:>2} device(s) detected", deviceCount ) ) );
for ( uint32_t i = 0; i < deviceCount; ++i ) {
VkPhysicalDeviceSubgroupProperties subgroupProps{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES };
VkPhysicalDeviceProperties2 props2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &subgroupProps };
vkGetPhysicalDeviceProperties2( devices[ i ], &props2 );
const VkPhysicalDeviceProperties& props = props2.properties;
VkPhysicalDeviceMemoryProperties memProps{};
vkGetPhysicalDeviceMemoryProperties( devices[ i ], &memProps );
VkDeviceSize vramBytes = 0;
for ( uint32_t h = 0; h < memProps.memoryHeapCount; ++h ) {
if ( memProps.memoryHeaps[ h ].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT ) vramBytes += memProps.memoryHeaps[ h ].size;
}
const char* typeStr = ( props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ) ? "Discrete" :
( props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ) ? "Integrated" :
( props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ) ? "Virtual" :
( props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ) ? "CPU" : "Other";
std::string driverStr = ( props.vendorID == 0x10DE )
? fmt::format( "{}.{:02d}", ( props.driverVersion >> 22 ) & 0x3FF, ( props.driverVersion >> 14 ) & 0x0FF )
: fmt::format( "{}.{}.{}", VK_API_VERSION_MAJOR( props.driverVersion ), VK_API_VERSION_MINOR( props.driverVersion ), VK_API_VERSION_PATCH( props.driverVersion ) );
std::string apiStr = fmt::format( "{}.{}.{:>3}", VK_API_VERSION_MAJOR( props.apiVersion ), VK_API_VERSION_MINOR( props.apiVersion ), VK_API_VERSION_PATCH( props.apiVersion ) );
fmt::print( "{}\n", cui::buildRule( 62, cui::DIM_GRAY, 2 ) );
fmt::print( "    {}[{:>2}]{} {:<38} {}({:<10} | Drv {:>9}){}\n", cui::VIOLET, i, cui::RESET, props.deviceName, cui::MID_GRAY, typeStr, driverStr, cui::RESET );
fmt::print( "         API {:<9} | VRAM {:>5.2f} GB | Subgroup {:>2} | Invoc {:>4} | Shared {:>3} KB\n",
apiStr, double( vramBytes ) / 1073741824.0, subgroupProps.subgroupSize, props.limits.maxComputeWorkGroupInvocations, props.limits.maxComputeSharedMemorySize / 1024 );
}
fmt::print( "{}\n", cui::buildRule( 62, cui::VIOLET, 2 ) );
}

void initDevice( SDL_Window* window, bool validation = true ) {
		VK_CHECK( volkInitialize() );

		vkb::InstanceBuilder ib;
		auto instRet = ib.set_app_name( "Violet" )
			.request_validation_layers( validation )
			.use_default_debug_messenger()
			.require_api_version( 1, 3, 0 )
			.build();
		vkb::Instance vkbInst = instRet.value();
		instance = vkbInst.instance;
		debugMessenger = vkbInst.debug_messenger;
		volkLoadInstance( instance );
		logAvailablePhysicalDevices();

		SDL_Vulkan_CreateSurface( window, instance, nullptr, &surface );

		VkPhysicalDeviceVulkan13Features f13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
		f13.dynamicRendering = VK_TRUE;
		f13.synchronization2 = VK_TRUE;

		VkPhysicalDeviceVulkan12Features f12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
		f12.bufferDeviceAddress               = VK_TRUE;
		f12.descriptorIndexing                = VK_TRUE;
		f12.scalarBlockLayout                 = VK_TRUE;
		f12.timelineSemaphore                 = VK_TRUE;
		f12.uniformAndStorageBuffer8BitAccess = VK_TRUE;

		VkPhysicalDeviceFeatures f10 = {};
		f10.wideLines = VK_TRUE;

		vkb::PhysicalDeviceSelector sel{ vkbInst };
		vkb::PhysicalDevice physSel = sel.set_minimum_version( 1, 3 )
			.set_required_features_13( f13 )
			.set_required_features_12( f12 )
			.set_required_features( f10 )
			.set_surface( surface )
			.select().value();

		vkb::Device vkbDev = vkb::DeviceBuilder{ physSel }.build().value();
		device         = vkbDev.device;
		physicalDevice = physSel.physical_device;
		volkLoadDevice( device );

		graphicsQueue       = vkbDev.get_queue( vkb::QueueType::graphics ).value();
		graphicsQueueFamily = vkbDev.get_queue_index( vkb::QueueType::graphics ).value();

		VkPhysicalDeviceProperties props;
		vkGetPhysicalDeviceProperties( physicalDevice, &props );
		timestampPeriod = props.limits.timestampPeriod;
		fmt::print( "  GPU Device   : {} (Vulkan {}.{})\n", props.deviceName,
			VK_API_VERSION_MAJOR( props.apiVersion ), VK_API_VERSION_MINOR( props.apiVersion ) );
		fmt::print( "  Push / Work  : {}B push | {}x{}x{} max group\n", props.limits.maxPushConstantsSize,
			props.limits.maxComputeWorkGroupSize[ 0 ], props.limits.maxComputeWorkGroupSize[ 1 ], props.limits.maxComputeWorkGroupSize[ 2 ] );

		VmaVulkanFunctions vmaFuncs = {};
		vmaFuncs.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
		vmaFuncs.vkGetDeviceProcAddr   = vkGetDeviceProcAddr;

		VmaAllocatorCreateInfo allocInfo = {};
		allocInfo.physicalDevice   = physicalDevice;
		allocInfo.device           = device;
		allocInfo.instance         = instance;
		allocInfo.flags            = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
		allocInfo.pVulkanFunctions = &vmaFuncs;
		VK_CHECK( vmaCreateAllocator( &allocInfo, &allocator ) );
	}

	void initSwapchain( uint32_t w, uint32_t h ) {
		vkb::SwapchainBuilder sb{ physicalDevice, device, surface };
		vkb::Swapchain vkbSc = sb.set_desired_format( { swapchainFormat, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR } )
			.set_desired_present_mode( VK_PRESENT_MODE_FIFO_KHR )
			.set_desired_extent( w, h )
			.add_image_usage_flags( VK_IMAGE_USAGE_TRANSFER_DST_BIT )
			.build().value();

		swapchain       = vkbSc.swapchain;
		swapchainExtent = vkbSc.extent;
		swapchainImages = vkbSc.get_images().value();
		swapchainViews  = vkbSc.get_image_views().value();

		presentSemaphores.resize( swapchainImages.size() );
		VkSemaphoreCreateInfo si = vk::semaphoreInfo();
		for ( size_t i = 0; i < swapchainImages.size(); ++i ) {
			VK_CHECK( vkCreateSemaphore( device, &si, nullptr, &presentSemaphores[ i ] ) );
		}
	}

	void destroySwapchain() {
		if ( swapchain != VK_NULL_HANDLE ) vkDestroySwapchainKHR( device, swapchain, nullptr );
		for ( auto v : swapchainViews ) vkDestroyImageView( device, v, nullptr );
		for ( auto s : presentSemaphores ) vkDestroySemaphore( device, s, nullptr );
		swapchainViews.clear(); presentSemaphores.clear();
		swapchain = VK_NULL_HANDLE;
	}

	void resizeSwapchain( uint32_t w, uint32_t h ) {
		vkDeviceWaitIdle( device );
		destroySwapchain();
		initSwapchain( w, h );
	}

	void initFrameSync() {
		frameTimeline.init( device, 0, "Frame Timeline" );
		VkCommandPoolCreateInfo pi = vk::commandPoolInfo( graphicsQueueFamily, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT );
		VkSemaphoreCreateInfo si   = vk::semaphoreInfo();

		std::vector< descriptorAllocator_t::poolSizeRatio_t > ratios = {
			{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4 },
			{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 },
			{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4 },
			{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 }
		};

		for ( uint32_t i = 0; i < FRAME_OVERLAP; ++i ) {
			VK_CHECK( vkCreateCommandPool( device, &pi, nullptr, &frames[ i ].commandPool ) );
			VkCommandBufferAllocateInfo ai = vk::commandBufferAllocInfo( frames[ i ].commandPool, 1 );
			VK_CHECK( vkAllocateCommandBuffers( device, &ai, &frames[ i ].mainCmd ) );
			VK_CHECK( vkCreateSemaphore( device, &si, nullptr, &frames[ i ].swapchainSemaphore ) );
			frames[ i ].descriptors.init( device, 512, ratios );
		}

		VK_CHECK( vkCreateCommandPool( device, &pi, nullptr, &immediatePool ) );
		VkCommandBufferAllocateInfo ai = vk::commandBufferAllocInfo( immediatePool, 1 );
		VK_CHECK( vkAllocateCommandBuffers( device, &ai, &immediateCmd ) );
		VkFenceCreateInfo fi = vk::fenceInfo( VK_FENCE_CREATE_SIGNALED_BIT );
		VK_CHECK( vkCreateFence( device, &fi, nullptr, &immediateFence ) );
	}

	void immediateSubmit( std::function< void( VkCommandBuffer ) >&& fn ) {
		VK_CHECK( vkResetFences( device, 1, &immediateFence ) );
		VK_CHECK( vkResetCommandBuffer( immediateCmd, 0 ) );
		VkCommandBufferBeginInfo bi = vk::commandBufferBeginInfo( VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT );
		VK_CHECK( vkBeginCommandBuffer( immediateCmd, &bi ) );
		fn( immediateCmd );
		VK_CHECK( vkEndCommandBuffer( immediateCmd ) );
		VkCommandBufferSubmitInfo ci = vk::commandBufferSubmitInfo( immediateCmd );
		VkSubmitInfo2 sub = vk::submitInfo( &ci, nullptr, nullptr );
		VK_CHECK( vkQueueSubmit2( graphicsQueue, 1, &sub, immediateFence ) );
		VK_CHECK( vkWaitForFences( device, 1, &immediateFence, VK_TRUE, UINT64_MAX ) );
	}

	allocatedBuffer_t createBuffer( size_t size, VkBufferUsageFlags usage, VmaMemoryUsage memUsage, const char* label = nullptr ) {
		VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		bi.size  = size;
		bi.usage = usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

		VmaAllocationCreateInfo ai = {};
		ai.usage = memUsage;
		ai.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;

		allocatedBuffer_t buf;
		VK_CHECK( vmaCreateBuffer( allocator, &bi, &ai, &buf.buffer, &buf.allocation, &buf.info ) );

		VkBufferDeviceAddressInfo dai = { VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, nullptr, buf.buffer };
		buf.deviceAddr = vkGetBufferDeviceAddress( device, &dai );
		if ( label ) setDebugName( device, VK_OBJECT_TYPE_BUFFER, uint64_t( buf.buffer ), label );
		return ( buf );
	}

	void destroyBuffer( allocatedBuffer_t& buf ) {
		if ( buf.buffer != VK_NULL_HANDLE ) {
			vmaDestroyBuffer( allocator, buf.buffer, buf.allocation );
			buf = {};
		}
	}

	allocatedImage_t createImage( VkExtent3D size, VkFormat format, VkImageUsageFlags usage, const char* label = nullptr, bool mipmapped = false ) {
		allocatedImage_t img;
		img.format = format;
		img.extent = size;

		VkImageCreateInfo ii = vk::imageCreateInfo( format, usage, size );
		img.numMips = ii.mipLevels = mipmapped ? ( uint32_t( std::floor( std::log2( std::max( size.width, size.height ) ) ) ) + 1 ) : 1;

		VmaAllocationCreateInfo ai = {};
		ai.usage         = VMA_MEMORY_USAGE_GPU_ONLY;
		ai.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
		VK_CHECK( vmaCreateImage( allocator, &ii, &ai, &img.image, &img.allocation, nullptr ) );

		VkImageAspectFlags aspect = ( format == VK_FORMAT_D32_SFLOAT ) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
		VkImageViewCreateInfo vi  = vk::imageViewCreateInfo( format, img.image, aspect, size.depth > 1 );
		vi.subresourceRange.levelCount = img.numMips;
		VK_CHECK( vkCreateImageView( device, &vi, nullptr, &img.imageView[ 0 ] ) );

		if ( mipmapped ) {
			for ( uint32_t i = 1; i < img.numMips; ++i ) {
				vi.subresourceRange.baseMipLevel = i;
				vi.subresourceRange.levelCount   = 1;
				VK_CHECK( vkCreateImageView( device, &vi, nullptr, &img.imageView[ i ] ) );
			}
		}
		if ( label ) setDebugName( device, VK_OBJECT_TYPE_IMAGE, uint64_t( img.image ), label );
		return ( img );
	}

	void uploadImage( allocatedImage_t& img, const void* data, size_t bytesPerPixel, bool mipmapped = false ) {
		const size_t dataSize = size_t( img.extent.width ) * img.extent.height * img.extent.depth * bytesPerPixel;
		allocatedBuffer_t stage = createBuffer( dataSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU );
		std::memcpy( stage.info.pMappedData, data, dataSize );

		immediateSubmit( [ & ]( VkCommandBuffer cmd ) {
			vk::transitionImage( cmd, img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
			VkBufferImageCopy region = { 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, img.extent };
			vkCmdCopyBufferToImage( cmd, stage.buffer, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region );
			if ( mipmapped ) vk::generateMipmaps( cmd, img.image, { img.extent.width, img.extent.height }, img.format );
			else vk::transitionImage( cmd, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL );
		} );
		destroyBuffer( stage );
	}

	void destroyImage( allocatedImage_t& img ) {
		for ( uint32_t i = 0; i < img.numMips; ++i ) {
			if ( img.imageView[ i ] != VK_NULL_HANDLE ) vkDestroyImageView( device, img.imageView[ i ], nullptr );
		}
		if ( img.image != VK_NULL_HANDLE ) vmaDestroyImage( allocator, img.image, img.allocation );
		img = {};
	}

	void shutdown() {
		if ( device == VK_NULL_HANDLE ) return;
		vkDeviceWaitIdle( device );
		mainDeletionQueue.flush();
		frameTimeline.destroy( device );
		for ( uint32_t i = 0; i < FRAME_OVERLAP; ++i ) {
			frames[ i ].deletionQueue.flush();
			frames[ i ].descriptors.destroyPools( device );
			vkDestroyCommandPool( device, frames[ i ].commandPool, nullptr );
			vkDestroySemaphore( device, frames[ i ].swapchainSemaphore, nullptr );
		}
		vkDestroyCommandPool( device, immediatePool, nullptr );
		vkDestroyFence( device, immediateFence, nullptr );
		destroySwapchain();
		vmaDestroyAllocator( allocator );
		vkDestroySurfaceKHR( instance, surface, nullptr );
		vkDestroyDevice( device, nullptr );
		vkb::destroy_debug_utils_messenger( instance, debugMessenger );
		vkDestroyInstance( instance, nullptr );
		device = VK_NULL_HANDLE;
	}
};

#endif
