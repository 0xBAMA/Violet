// =============================================================================
// vulkanContext.h - Core Vulkan 1.3 Device, Swapchain, VMA & Frame Sync
// =============================================================================
#ifndef VULKANCONTEXT_H
#define VULKANCONTEXT_H

#include "../consoleUI.h"
#include "vkDescriptors.h"
#include "vkHelpers.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <VkBootstrap.h>
#include <cstring>
#include <vector>

constexpr uint32_t FRAME_OVERLAP = 2;

namespace vk {
struct timelineSemaphore_t {
	VkSemaphore handle = VK_NULL_HANDLE;
	uint64_t value	   = 0;

	void init( VkDevice device, uint64_t initial = 0 ) {
		value = initial;
		VkSemaphoreTypeCreateInfo typeInfo{ VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO };
		typeInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
		typeInfo.initialValue  = initial;
		VkSemaphoreCreateInfo info{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &typeInfo };
		VK_CHECK( vkCreateSemaphore( device, &info, nullptr, &handle ) );
	}

	uint64_t advance() { return ( ++value ); }

	void wait( VkDevice device, uint64_t target ) const {
		if ( target == 0 ) return;
		VkSemaphoreWaitInfo info{ VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO };
		info.semaphoreCount = 1;
		info.pSemaphores    = &handle;
		info.pValues	    = &target;
		VK_CHECK( vkWaitSemaphores( device, &info, UINT64_MAX ) );
	}

	void destroy( VkDevice device ) {
		if ( handle != VK_NULL_HANDLE ) vkDestroySemaphore( device, handle, nullptr );
		handle = VK_NULL_HANDLE;
	}
};
} // namespace vk

struct gpuDeviceInfo_t {
	uint32_t index = 0;
	std::string name, type, driver, api;
	double vramGB	  = 0.0;
	uint32_t subgroup = 0, maxInvoc = 0, sharedKB = 0;
	bool selected = false;
};

struct gpuReport_t {
	std::vector< gpuDeviceInfo_t > gpus;
	std::string activeDevice, pushWork;
};

struct frameData_t {
	VkSemaphore swapchainSemaphore = VK_NULL_HANDLE;
	VkCommandPool commandPool      = VK_NULL_HANDLE;
	VkCommandBuffer mainCmd	       = VK_NULL_HANDLE;
	descriptorAllocator_t descriptors;
	deletionQueue_t deletionQueue;
};

struct vulkanContext_t {
	VkInstance instance			= VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
	VkPhysicalDevice physicalDevice		= VK_NULL_HANDLE;
	VkDevice device				= VK_NULL_HANDLE;
	VkSurfaceKHR surface			= VK_NULL_HANDLE;
	VmaAllocator allocator			= VK_NULL_HANDLE;
	VkQueue graphicsQueue			= VK_NULL_HANDLE;
	uint32_t graphicsQueueFamily		= 0;
	float timestampPeriod			= 1.0f;

	VkSwapchainKHR swapchain   = VK_NULL_HANDLE;
	VkFormat swapchainFormat   = VK_FORMAT_B8G8R8A8_UNORM;
	VkExtent2D swapchainExtent = { 0, 0 };
	std::vector< VkImage > swapchainImages;
	std::vector< VkImageView > swapchainViews;
	std::vector< VkSemaphore > presentSemaphores;

	frameData_t frames[ FRAME_OVERLAP ];
	vk::timelineSemaphore_t frameTimeline;
	uint64_t frameNumber = 0;

	VkFence immediateFence	     = VK_NULL_HANDLE;
	VkCommandPool immediatePool  = VK_NULL_HANDLE;
	VkCommandBuffer immediateCmd = VK_NULL_HANDLE;
	deletionQueue_t mainDeletionQueue;
	gpuReport_t gpuReport;

	frameData_t& currentFrame() { return ( frames[ frameNumber % FRAME_OVERLAP ] ); }
	void initDevice( SDL_Window* window, bool validation = true ) {
		VK_CHECK( volkInitialize() );
		uint32_t sdlExtCount	   = 0;
		const char* const* sdlExts = SDL_Vulkan_GetInstanceExtensions( &sdlExtCount );
		vkb::InstanceBuilder ib;
		for ( uint32_t i = 0; i < sdlExtCount; ++i )
			ib.enable_extension( sdlExts[ i ] );
		auto vkbInst = ib.set_app_name( "Violet" )
				   .request_validation_layers( validation )
				   .use_default_debug_messenger()
				   .require_api_version( 1, 3, 0 )
				   .build()
				   .value();
		instance       = vkbInst.instance;
		debugMessenger = vkbInst.debug_messenger;
		volkLoadInstance( instance );
		SDL_Vulkan_CreateSurface( window, instance, nullptr, &surface );

		VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
		f13.dynamicRendering		   = VK_TRUE;
		f13.synchronization2		   = VK_TRUE;
		f13.shaderDemoteToHelperInvocation = VK_TRUE;

		VkPhysicalDeviceVulkan12Features f12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
		f12.bufferDeviceAddress				 = VK_TRUE;
		f12.descriptorIndexing				 = VK_TRUE;
		f12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
		f12.descriptorBindingStorageImageUpdateAfterBind = VK_TRUE;
		f12.descriptorBindingPartiallyBound		 = VK_TRUE;
		f12.runtimeDescriptorArray			 = VK_TRUE;
		f12.shaderSampledImageArrayNonUniformIndexing	 = VK_TRUE;
		f12.shaderStorageImageArrayNonUniformIndexing	 = VK_TRUE;
		f12.scalarBlockLayout				 = VK_TRUE;
		f12.timelineSemaphore				 = VK_TRUE;
		f12.uniformAndStorageBuffer8BitAccess		 = VK_TRUE;

		VkPhysicalDeviceFeatures f10{};
		f10.independentBlend = VK_TRUE;
		vkb::PhysicalDeviceSelector sel{ vkbInst };
		auto physRet = sel.set_minimum_version( 1, 3 )
				   .set_required_features( f10 )
				   .set_required_features_13( f13 )
				   .set_required_features_12( f12 )
				   .set_surface( surface )
				   .select();

		if ( !physRet ) {
			fmt::print( stderr, "[Vulkan] PhysicalDeviceSelector failed: {}\n", physRet.error().message() );
			std::abort();
		}
		vkb::PhysicalDevice phys = physRet.value();
		uint32_t gpuCount	 = 0;
		vkEnumeratePhysicalDevices( instance, &gpuCount, nullptr );
		std::vector< VkPhysicalDevice > gpus( gpuCount );
		vkEnumeratePhysicalDevices( instance, &gpuCount, gpus.data() );

		gpuReport.gpus.clear();
		fmt::print( "{}\n{}\n", cui::buildField( "System GPUs", fmt::format( "{} device(s) detected", gpuCount ) ),
			    cui::buildRule( 64, cui::DIM_GRAY, 2 ) );
		for ( uint32_t i = 0; i < gpuCount; ++i ) {
			VkPhysicalDeviceSubgroupProperties sub{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES };
			VkPhysicalDeviceProperties2 p2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &sub };
			vkGetPhysicalDeviceProperties2( gpus[ i ], &p2 );
			const auto& p = p2.properties;

			VkPhysicalDeviceMemoryProperties mp{};
			vkGetPhysicalDeviceMemoryProperties( gpus[ i ], &mp );
			VkDeviceSize vram = 0;
			for ( uint32_t h = 0; h < mp.memoryHeapCount; ++h )
				if ( mp.memoryHeaps[ h ].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT ) vram += mp.memoryHeaps[ h ].size;

			const char* dtype = ( p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU )
						? "Discrete"
						: ( p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "Integrated" : "Other" );
			std::string drv	  = ( p.vendorID == 0x10DE )
						? fmt::format( "{}.{:02d}", ( p.driverVersion >> 22 ) & 0x3FF, ( p.driverVersion >> 14 ) & 0xFF )
						: fmt::format( "{}.{}.{}", VK_API_VERSION_MAJOR( p.driverVersion ),
							       VK_API_VERSION_MINOR( p.driverVersion ), VK_API_VERSION_PATCH( p.driverVersion ) );
			const bool isSel  = ( gpus[ i ] == phys.physical_device );
			const auto col	  = isSel ? cui::VIOLET : cui::DIM_GRAY;
			gpuReport.gpus.push_back(
			    gpuDeviceInfo_t{ i, p.deviceName, dtype, drv,
					     fmt::format( "{}.{}.{}", VK_API_VERSION_MAJOR( p.apiVersion ), VK_API_VERSION_MINOR( p.apiVersion ),
							  VK_API_VERSION_PATCH( p.apiVersion ) ),
					     double( vram ) / 1073741824.0, sub.subgroupSize, p.limits.maxComputeWorkGroupInvocations,
					     p.limits.maxComputeSharedMemorySize / 1024, isSel } );

			fmt::print( "    {}[ {} ]{} {}{:<38}{} ({:<10} | Drv {:>8})\n", col, i, cui::RESET, cui::LIGHT, p.deviceName, cui::RESET,
				    dtype, drv );
			fmt::print( "          API {}.{}.{:<6} | VRAM {:5.2f} GB | Subgroup {:2} | Invoc {:4} | Shared {:2} KB\n{}\n",
				    VK_API_VERSION_MAJOR( p.apiVersion ), VK_API_VERSION_MINOR( p.apiVersion ), VK_API_VERSION_PATCH( p.apiVersion ),
				    double( vram ) / 1073741824.0, sub.subgroupSize, p.limits.maxComputeWorkGroupInvocations,
				    p.limits.maxComputeSharedMemorySize / 1024, cui::buildRule( 64, cui::DIM_GRAY, 2 ) );
		}
		fmt::print( "{}\n{}\n",
			    cui::buildField( "GPU Device", fmt::format( "{} (Vulkan {}.{})", phys.properties.deviceName,
									VK_API_VERSION_MAJOR( phys.properties.apiVersion ),
									VK_API_VERSION_MINOR( phys.properties.apiVersion ) ) ),
			    cui::buildField( "Push / Work", fmt::format( "{}B push | {}x{}x{} max group", phys.properties.limits.maxPushConstantsSize,
									 phys.properties.limits.maxComputeWorkGroupSize[ 0 ],
									 phys.properties.limits.maxComputeWorkGroupSize[ 1 ],
									 phys.properties.limits.maxComputeWorkGroupSize[ 2 ] ) ) );
		gpuReport.activeDevice =
		    fmt::format( "{} (Vulkan {}.{})", phys.properties.deviceName, VK_API_VERSION_MAJOR( phys.properties.apiVersion ),
				 VK_API_VERSION_MINOR( phys.properties.apiVersion ) );
		gpuReport.pushWork = fmt::format(
		    "{}B push | {}x{}x{} max group", phys.properties.limits.maxPushConstantsSize, phys.properties.limits.maxComputeWorkGroupSize[ 0 ],
		    phys.properties.limits.maxComputeWorkGroupSize[ 1 ], phys.properties.limits.maxComputeWorkGroupSize[ 2 ] );
		physicalDevice	= phys.physical_device;
		timestampPeriod = phys.properties.limits.timestampPeriod;

		vkb::DeviceBuilder db{ phys };
		vkb::Device vkbDev  = db.build().value();
		device		    = vkbDev.device;
		graphicsQueue	    = vkbDev.get_queue( vkb::QueueType::graphics ).value();
		graphicsQueueFamily = vkbDev.get_queue_index( vkb::QueueType::graphics ).value();
		volkLoadDevice( device );

		VmaVulkanFunctions vmaFuncs{};
		vmaFuncs.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
		vmaFuncs.vkGetDeviceProcAddr   = vkGetDeviceProcAddr;

		VmaAllocatorCreateInfo allocInfo{};
		allocInfo.vulkanApiVersion = VK_API_VERSION_1_3;
		allocInfo.physicalDevice   = physicalDevice;
		allocInfo.device	   = device;
		allocInfo.instance	   = instance;
		allocInfo.flags		   = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
		allocInfo.pVulkanFunctions = &vmaFuncs;
		VK_CHECK( vmaCreateAllocator( &allocInfo, &allocator ) );
	}

	bool initSwapchain( uint32_t w, uint32_t h ) {
		if ( w == 0 || h == 0 ) return ( false );
		vkb::SwapchainBuilder sb{ physicalDevice, device, surface };
		swapchainFormat = VK_FORMAT_B8G8R8A8_UNORM;
		auto vkbSwapRet = sb.set_desired_format( { swapchainFormat, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR } )
				      .set_desired_present_mode( VK_PRESENT_MODE_FIFO_KHR )
				      .set_desired_extent( w, h )
				      .add_image_usage_flags( VK_IMAGE_USAGE_TRANSFER_DST_BIT )
				      .build();
		if ( !vkbSwapRet ) return ( false );
		auto vkbSwap	= vkbSwapRet.value();
		swapchainExtent = vkbSwap.extent;
		swapchain	= vkbSwap.swapchain;
		swapchainImages = vkbSwap.get_images().value();
		swapchainViews	= vkbSwap.get_image_views().value();

		presentSemaphores.resize( swapchainImages.size() );
		auto semInfo = vk::semaphoreInfo();
		for ( auto& s : presentSemaphores )
			VK_CHECK( vkCreateSemaphore( device, &semInfo, nullptr, &s ) );
		return ( true );
	}

	void destroySwapchain() {
		for ( auto s : presentSemaphores )
			vkDestroySemaphore( device, s, nullptr );
		presentSemaphores.clear();
		for ( auto v : swapchainViews )
			vkDestroyImageView( device, v, nullptr );
		swapchainViews.clear();
		if ( swapchain != VK_NULL_HANDLE ) vkDestroySwapchainKHR( device, swapchain, nullptr );
		swapchain = VK_NULL_HANDLE;
	}

	bool resizeSwapchain( uint32_t w, uint32_t h ) {
		if ( w == 0 || h == 0 ) return ( false );
		vkDeviceWaitIdle( device );
		destroySwapchain();
		return initSwapchain( w, h );
	}
	void initFrameSync() {
		auto poolInfo = vk::commandPoolInfo( graphicsQueueFamily, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT );
		auto semInfo  = vk::semaphoreInfo();
		auto fInfo    = vk::fenceInfo();

		VK_CHECK( vkCreateCommandPool( device, &poolInfo, nullptr, &immediatePool ) );
		auto immAlloc = vk::commandBufferAllocInfo( immediatePool, 1 );
		VK_CHECK( vkAllocateCommandBuffers( device, &immAlloc, &immediateCmd ) );
		VK_CHECK( vkCreateFence( device, &fInfo, nullptr, &immediateFence ) );

		frameTimeline.init( device, 0 );
		std::vector< descriptorAllocator_t::poolSizeRatio_t > ratios = { { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 3.0f },
										 { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3.0f },
										 { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3.0f },
										 { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4.0f } };

		for ( uint32_t i = 0; i < FRAME_OVERLAP; ++i ) {
			VK_CHECK( vkCreateCommandPool( device, &poolInfo, nullptr, &frames[ i ].commandPool ) );
			auto cmdAlloc = vk::commandBufferAllocInfo( frames[ i ].commandPool, 1 );
			VK_CHECK( vkAllocateCommandBuffers( device, &cmdAlloc, &frames[ i ].mainCmd ) );
			VK_CHECK( vkCreateSemaphore( device, &semInfo, nullptr, &frames[ i ].swapchainSemaphore ) );
			frames[ i ].descriptors.init( device, 256, ratios );
		}
	}

	void immediateSubmit( std::function< void( VkCommandBuffer cmd ) >&& fn ) {
		VK_CHECK( vkResetFences( device, 1, &immediateFence ) );
		VK_CHECK( vkResetCommandBuffer( immediateCmd, 0 ) );
		auto beginInfo = vk::commandBufferBeginInfo( VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT );
		VK_CHECK( vkBeginCommandBuffer( immediateCmd, &beginInfo ) );
		fn( immediateCmd );
		VK_CHECK( vkEndCommandBuffer( immediateCmd ) );
		auto cmdInfo = vk::commandBufferSubmitInfo( immediateCmd );
		auto subInfo = vk::submitInfo( &cmdInfo, nullptr, nullptr );
		VK_CHECK( vkQueueSubmit2( graphicsQueue, 1, &subInfo, immediateFence ) );
		VK_CHECK( vkWaitForFences( device, 1, &immediateFence, VK_TRUE, UINT64_MAX ) );
	}

	allocatedBuffer_t createBuffer( size_t allocSize, VkBufferUsageFlags usage, VmaMemoryUsage memUsage, const char* name = "" ) {
		VkBufferCreateInfo bufInfo{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
		bufInfo.size  = allocSize;
		bufInfo.usage = usage;
		VmaAllocationCreateInfo vmaInfo{};
		vmaInfo.usage = memUsage;
		vmaInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;
		allocatedBuffer_t buf{};
		VK_CHECK( vmaCreateBuffer( allocator, &bufInfo, &vmaInfo, &buf.buffer, &buf.allocation, &buf.info ) );
		if ( usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT ) {
			VkBufferDeviceAddressInfo addrInfo{ VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
			addrInfo.buffer = buf.buffer;
			buf.deviceAddr	= vkGetBufferDeviceAddress( device, &addrInfo );
		}
		setDebugName( device, VK_OBJECT_TYPE_BUFFER, uint64_t( buf.buffer ), name );
		return ( buf );
	}

	void destroyBuffer( const allocatedBuffer_t& buf ) {
		if ( buf.buffer != VK_NULL_HANDLE ) vmaDestroyBuffer( allocator, buf.buffer, buf.allocation );
	}
	void deferDestroyBuffer( allocatedBuffer_t buf ) {
		if ( buf.buffer != VK_NULL_HANDLE )
			frames[ ( frameNumber + 1 ) % FRAME_OVERLAP ].deletionQueue.push( [ this, buf ]() { destroyBuffer( buf ); } );
	}

	allocatedImage_t createImage( VkExtent3D size, VkFormat format, VkImageUsageFlags usage, const std::string& name, bool mipmapped = false ) {
		return createImage( size, format, usage, name.c_str(), mipmapped );
	}

	allocatedImage_t createImage( VkExtent3D size, VkFormat format, VkImageUsageFlags usage, const char* name = "", bool mipmapped = false ) {
		allocatedImage_t img{};
		img.format  = format;
		img.extent  = size;
		img.numMips = mipmapped ? uint32_t( std::floor( std::log2( std::max( size.width, size.height ) ) ) ) + 1 : 1;

		VkImageCreateInfo info = vk::imageCreateInfo( format, usage, size );
		info.mipLevels	       = img.numMips;
		VmaAllocationCreateInfo vmaInfo{};
		vmaInfo.usage	      = VMA_MEMORY_USAGE_GPU_ONLY;
		vmaInfo.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
		VK_CHECK( vmaCreateImage( allocator, &info, &vmaInfo, &img.image, &img.allocation, nullptr ) );

		const bool isDepth		  = ( format == VK_FORMAT_D32_SFLOAT );
		VkImageAspectFlags aspect	  = isDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
		VkImageViewCreateInfo vInfo	  = vk::imageViewCreateInfo( format, img.image, aspect, size.depth > 1 );
		vInfo.subresourceRange.levelCount = img.numMips;
		VK_CHECK( vkCreateImageView( device, &vInfo, nullptr, &img.imageView[ 0 ] ) );
		for ( uint32_t m = 1; m < img.numMips && m < 16; ++m ) {
			VkImageViewCreateInfo mInfo	    = vk::imageViewCreateInfo( format, img.image, aspect, size.depth > 1 );
			mInfo.subresourceRange.baseMipLevel = m;
			mInfo.subresourceRange.levelCount   = 1;
			VK_CHECK( vkCreateImageView( device, &mInfo, nullptr, &img.imageView[ m ] ) );
		}
		setDebugName( device, VK_OBJECT_TYPE_IMAGE, uint64_t( img.image ), name );
		setDebugName( device, VK_OBJECT_TYPE_IMAGE_VIEW, uint64_t( img.imageView[ 0 ] ), ( std::string( name ) + "_View" ).c_str() );
		return ( img );
	}

	void uploadImage( allocatedImage_t& img, const void* data, size_t bytesPerPixel, bool mipmapped = false ) {
		const size_t dataSize	= size_t( img.extent.width ) * img.extent.height * img.extent.depth * bytesPerPixel;
		allocatedBuffer_t stage = createBuffer( dataSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY );
		std::memcpy( stage.info.pMappedData, data, dataSize );

		immediateSubmit( [ & ]( VkCommandBuffer cmd ) {
			vk::transitionImage( cmd, img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
			VkBufferImageCopy copyRegion{};
			copyRegion.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
			copyRegion.imageExtent	    = img.extent;
			vkCmdCopyBufferToImage( cmd, stage.buffer, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copyRegion );
			if ( mipmapped ) {
				vk::generateMipmaps( cmd, img.image, { img.extent.width, img.extent.height }, img.format );
				img.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
			} else {
				vk::transitionImage( cmd, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL );
				img.layout = VK_IMAGE_LAYOUT_GENERAL;
			}
		} );
		destroyBuffer( stage );
	}

	void destroyImage( const allocatedImage_t& img ) {
		for ( uint32_t i = 0; i < 16; ++i ) {
			if ( img.imageView[ i ] != VK_NULL_HANDLE ) vkDestroyImageView( device, img.imageView[ i ], nullptr );
		}
		if ( img.image != VK_NULL_HANDLE ) vmaDestroyImage( allocator, img.image, img.allocation );
	}

	void shutdown() {
		mainDeletionQueue.flush();
		for ( uint32_t i = 0; i < FRAME_OVERLAP; ++i ) {
			frames[ i ].deletionQueue.flush();
			frames[ i ].descriptors.destroyPools( device );
			vkDestroyCommandPool( device, frames[ i ].commandPool, nullptr );
			vkDestroySemaphore( device, frames[ i ].swapchainSemaphore, nullptr );
		}
		frameTimeline.destroy( device );
		vkDestroyCommandPool( device, immediatePool, nullptr );
		vkDestroyFence( device, immediateFence, nullptr );
		destroySwapchain();
		vmaDestroyAllocator( allocator );
		vkDestroyDevice( device, nullptr );
		vkDestroySurfaceKHR( instance, surface, nullptr );
		vkb::destroy_debug_utils_messenger( instance, debugMessenger );
		vkDestroyInstance( instance, nullptr );
		device = VK_NULL_HANDLE;
	}
};

#endif
