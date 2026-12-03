// =============================================================================
// engine.h - Core Engine Base & Application Boundary
//   - Separates low-level Vulkan/SDL plumbing from creative application code
//   - Owns window_t, inputHandler_t, vulkanContext_t, and pipelineManager_t
//   - Manages timeline-semaphore frame pacing, swapchain blits, and resize
//   - Exposes virtual hooks: onInit(), onUpdate(), onRecord(cmd), onShutdown()
// =============================================================================
#ifndef ENGINE_H
#define ENGINE_H

#include "consoleUI.h"
#include "inputHandler.h"
#include "terminal.h"
#include "textRenderer.h"
#include "vk/bindlessRegistry.h"
#include "vk/pipelineManager.h"
#include "vk/textureManager.h"
#include "vk/vulkanContext.h"
#include "window.h"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <glm/gtc/packing.hpp>
#include <random>
#include <stb_image_write.h>
#include <thread>

struct engineBase_t {
	window_t window;
	inputHandler_t input;
	vulkanContext_t vkCtx;
	pipelineManager_t pipelines;
	bindlessRegistry_t bindless;
	textureManager_t textures;
	textRenderer_t text;
	terminal_t terminal;
	bool screenshotPending	  = false;
	uint64_t lastScreenshotMs = 0;
	allocatedImage_t drawImage;
	allocatedImage_t depthImage;
	VkExtent2D drawExtent = { 0, 0 };
	float renderScale     = 1.0f;
	bool running	      = true;
	bool resizePending    = false;

	virtual void onInit() {}
	virtual void onUpdate( float dt ) {}
	virtual void onRecord( VkCommandBuffer cmd ) {}
	virtual void onShutdown() {}
	virtual ~engineBase_t() = default;

	uint32_t genSeed() {
		static thread_local std::mt19937 rng( std::random_device{}() );
		return ( std::uniform_int_distribution< uint32_t >{}( rng ) );
	}

	void createRenderTargets( uint32_t w, uint32_t h ) {
		drawImage = vkCtx.createImage( { w, h, 1 }, VK_FORMAT_R16G16B16A16_SFLOAT,
			VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, "Draw Image" );
		depthImage = vkCtx.createImage( { w, h, 1 }, VK_FORMAT_D32_SFLOAT,
			VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "Depth Image" );
		vkCtx.immediateSubmit( [ & ]( VkCommandBuffer cmd ) {
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
			vk::transitionImage( cmd, depthImage, VK_IMAGE_LAYOUT_GENERAL, true );
		} );
	}

	void destroyRenderTargets() {
		vkCtx.destroyImage( drawImage );
		vkCtx.destroyImage( depthImage );
	}

	bool init( const char* title = "Violet", int width = 0, int height = 0 ) {
		if ( !SDL_Init( SDL_INIT_VIDEO ) ) return ( false );
		if ( !window.init( title, width, height ) ) return ( false );
		input.window = window.handle;


		cui::initConsole();
		fmt::print( "{}", cui::buildVioletBanner( "Vulkan 1.3" ) );
		vkCtx.initDevice( window.handle, true );
		vkCtx.initSwapchain( uint32_t( window.size.x ), uint32_t( window.size.y ) );
		vkCtx.initFrameSync();
		createRenderTargets( uint32_t( window.size.x ), uint32_t( window.size.y ) );

		pipelines.device = vkCtx.device;
		onInit();
		fmt::print( "{}\n", cui::buildRule( 64, cui::VIOLET, 0 ) );
		return ( true );
	}

	void processEvents() {
		SDL_Event e;
		while ( SDL_PollEvent( &e ) ) {
			if ( e.type == SDL_EVENT_QUIT ) running = false;
			if ( e.type == SDL_EVENT_WINDOW_RESIZED ) resizePending = true;
			input.processEvent( e );
		}
		input.update();
		terminal.update( input );
		for ( const auto& b : terminal.keybinds ) {
			if ( !b.fn ) continue;
			if ( b.shift != input.shiftHeld() ) continue;
			if ( input.getState4( keyName_t( b.key ) ) == KEYSTATE_RISING ) b.fn();
		}
	}

	void handleResize() {
		ivec2 sz = window.getSize();
		if ( sz.x <= 0 || sz.y <= 0 ) return;
		vkDeviceWaitIdle( vkCtx.device );
		vkCtx.resizeSwapchain( uint32_t( sz.x ), uint32_t( sz.y ) );
		destroyRenderTargets();
		createRenderTargets( uint32_t( sz.x ), uint32_t( sz.y ) );
		text.resize( { uint32_t( sz.x ), uint32_t( sz.y ) } );
		terminal.bannerDirty = true;
		if ( terminal.cvars.isValid( "r_width" ) ) terminal.cvars[ "r_width" ].data.x = float( sz.x );
		if ( terminal.cvars.isValid( "r_height" ) ) terminal.cvars[ "r_height" ].data.x = float( sz.y );
		resizePending = false;
	}

	void drawFrame() {
		const uint64_t waitVal = ( vkCtx.frameNumber >= FRAME_OVERLAP ) ? ( vkCtx.frameNumber - FRAME_OVERLAP + 1 ) : 0;
		vkCtx.frameTimeline.wait( vkCtx.device, waitVal );

		auto& frame = vkCtx.currentFrame();
		frame.deletionQueue.flush();
		frame.descriptors.clearPools( vkCtx.device );

		uint32_t imgIdx = 0;
		VkResult acq = vkAcquireNextImageKHR( vkCtx.device, vkCtx.swapchain, UINT64_MAX, frame.swapchainSemaphore, VK_NULL_HANDLE, &imgIdx );
		if ( acq == VK_ERROR_OUT_OF_DATE_KHR ) { resizePending = true; return; }

		drawExtent.width  = uint32_t( std::min( vkCtx.swapchainExtent.width, drawImage.extent.width ) * renderScale );
		drawExtent.height = uint32_t( std::min( vkCtx.swapchainExtent.height, drawImage.extent.height ) * renderScale );

		VkCommandBuffer cmd = frame.mainCmd;
		VK_CHECK( vkResetCommandBuffer( cmd, 0 ) );
		VkCommandBufferBeginInfo bi = vk::commandBufferBeginInfo( VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT );
		VK_CHECK( vkBeginCommandBuffer( cmd, &bi ) );

		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );

		onRecord( cmd );

		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
		vk::transitionImage( cmd, vkCtx.swapchainImages[ imgIdx ], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		vk::copyImage( cmd, drawImage.image, vkCtx.swapchainImages[ imgIdx ], drawExtent, vkCtx.swapchainExtent );
		vk::transitionImage( cmd, vkCtx.swapchainImages[ imgIdx ], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR );

		VK_CHECK( vkEndCommandBuffer( cmd ) );

		const uint64_t sigVal = vkCtx.frameTimeline.advance();
		VkCommandBufferSubmitInfo cmdInfo = vk::commandBufferSubmitInfo( cmd );
		VkSemaphoreSubmitInfo waitInfo    = vk::semaphoreSubmitInfo( VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, frame.swapchainSemaphore );
		VkSemaphoreSubmitInfo sigInfos[ 2 ] = {
			vk::semaphoreSubmitInfo( VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, vkCtx.presentSemaphores[ imgIdx ] ),
			vkCtx.frameTimeline.submitInfo( VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, sigVal )
		};

		VkSubmitInfo2 sub = { VK_STRUCTURE_TYPE_SUBMIT_INFO_2, nullptr, 0, 1, &waitInfo, 1, &cmdInfo, 2, sigInfos };
		VK_CHECK( vkQueueSubmit2( vkCtx.graphicsQueue, 1, &sub, VK_NULL_HANDLE ) );

		VkPresentInfoKHR pi = { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &vkCtx.presentSemaphores[ imgIdx ], 1, &vkCtx.swapchain, &imgIdx, nullptr };
		VkResult pres = vkQueuePresentKHR( vkCtx.graphicsQueue, &pi );
		if ( pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR ) resizePending = true;

		vkCtx.frameNumber++;
	}

	void mainLoop() {
		auto lastTime = std::chrono::high_resolution_clock::now();
		while ( running ) {
			auto now = std::chrono::high_resolution_clock::now();
			float dt = std::chrono::duration< float >( now - lastTime ).count();
			lastTime = now;
			processEvents();
			if ( resizePending ) handleResize();
			onUpdate( dt );
			if ( !resizePending ) drawFrame();
		}
	}

	void shutdown() {
		vkDeviceWaitIdle( vkCtx.device );
		onShutdown();
		pipelines.destroyAll();
		destroyRenderTargets();
		vkCtx.shutdown();
		window.destroy();
		SDL_Quit();
	}
};

#endif
