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
#include "lineRenderer.h"
#include "sphereRenderer.h"
#include "terminal.h"
#include "textRenderer.h"
#include "util/systemCompat.h"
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
	lineRenderer_t lines;
	sphereRenderer_t spheres;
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
		drawImage  = vkCtx.createImage( { w, h, 1 }, VK_FORMAT_R16G16B16A16_SFLOAT,
						VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
						    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
						"Draw Image" );
		depthImage = vkCtx.createImage(
		    { w, h, 1 }, VK_FORMAT_D32_SFLOAT,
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

	void bindKey( int key, const std::string& chord, const std::string& action, const std::string& desc, std::function< void() > fn,
		      bool shift = false ) {
		terminal.registerBind( key, shift, chord, action, desc, std::move( fn ) );
	}

	void requestScreenshot() {
		uint64_t now = SDL_GetTicks();
		if ( screenshotPending || ( now - lastScreenshotMs ) < 350 ) return;
		screenshotPending = true;
		lastScreenshotMs  = now;
	}

	void saveDrawImagePng( allocatedBuffer_t& stage, uint32_t w, uint32_t h ) {
		std::filesystem::path dir = std::filesystem::path( PROJECT_ROOT_DIR ) / "captures";
		std::error_code ec;
		std::filesystem::create_directories( dir, ec );
		std::time_t now = std::time( nullptr );
		std::tm tm	= agnosticLocaltime( now );
		char buf[ 64 ];
		std::strftime( buf, sizeof( buf ), "violet_%Y%m%d_%H%M%S.png", &tm );
		std::filesystem::path out = dir / buf;

		void* mapped = stage.info.pMappedData;
		bool didMap  = false;
		if ( !mapped ) {
			vmaMapMemory( vkCtx.allocator, stage.allocation, &mapped );
			didMap = true;
		}
		const auto* src = reinterpret_cast< const uint16_t* >( mapped );
		std::vector< uint8_t > rgba( size_t( w ) * size_t( h ) * 4 );
		for ( size_t i = 0; i < rgba.size(); ++i ) {
			if ( ( i & 3u ) == 3u ) {
				rgba[ i ] = 255;
				continue;
			}
			float v	  = std::clamp( glm::unpackHalf1x16( src[ i ] ), 0.f, 1.f );
			rgba[ i ] = uint8_t( v * 255.0f + 0.5f );
		}
		if ( didMap ) vmaUnmapMemory( vkCtx.allocator, stage.allocation );
		std::string outStr = out.generic_string();
		if ( stbi_write_png( outStr.c_str(), int( w ), int( h ), 4, rgba.data(), int( w * 4 ) ) ) {
			terminal.logScreenshot( outStr, w, h );
			VIOLET_LOG( "Screenshot saved: {}", outStr );
		} else {
			VIOLET_ERR( "Failed to write screenshot: {}", outStr );
		}
	}

	bool init( const char* title = "Violet", int width = 0, int height = 0 ) {
		cui::profiler_t::instance().reset();
		std::set_terminate( []() {
			cui::profiler_t::instance().dumpTree( "Startup Call Hierarchy (Aborted)" );
			std::_Exit( 1 );
		} );
		{
			PROFILE_SCOPE( "engineBase_t::init" );
			{
				terminal.bindCvarInt( "r_width", int( width ), "Window width in pixels", [ this ]( int w ) {
					w = std::clamp( w, 320, 7680 );
					if ( window.handle ) {
						int h = 0;
						SDL_GetWindowSize( window.handle, nullptr, &h );
						SDL_SetWindowSize( window.handle, w, h );
					}
				} );
				terminal.bindCvarInt( "r_height", int( height ), "Window height in pixels", [ this ]( int h ) {
					h = std::clamp( h, 240, 4320 );
					if ( window.handle ) {
						int w = 0;
						SDL_GetWindowSize( window.handle, &w, nullptr );
						SDL_SetWindowSize( window.handle, w, h );
					}
				} );
				terminal.addCvar( "con_height", cvarType_e::FLOAT, "Console screen height fraction (0.15 - 0.95)" );
				terminal.cvars[ "con_height" ].data.x = 0.48f;
				terminal.addCvar( "con_alpha", cvarType_e::FLOAT, "Console background opacity (0.15 - 1.0)" );
				terminal.cvars[ "con_alpha" ].data.x = 1.0f;
				terminal.loadYaml( PROJECT_ROOT_DIR "/violet.yaml" );
				width  = uint32_t( terminal.cvars[ "r_width" ].data.x );
				height = uint32_t( terminal.cvars[ "r_height" ].data.x );
				PROFILE_SCOPE( "SDL_Init & Window" );
				if ( !SDL_Init( SDL_INIT_VIDEO ) || !window.init( title, width, height ) ) return ( false );
			}
			input.window = window.handle;
			cui::initConsole();
			fmt::print( "{}", cui::buildVioletBanner( "Vulkan 1.3" ) );
			{
				PROFILE_SCOPE( "vkCtx.initDevice" );
				vkCtx.initDevice( window.handle, true );
			}
			{
				PROFILE_SCOPE( "vkCtx.initSwapchain" );
				vkCtx.initSwapchain( uint32_t( window.size.x ), uint32_t( window.size.y ) );
			}
			{
				PROFILE_SCOPE( "vkCtx.initFrameSync" );
				vkCtx.initFrameSync();
			}
			{
				PROFILE_SCOPE( "createRenderTargets" );
				createRenderTargets( uint32_t( window.size.x ), uint32_t( window.size.y ) );
			}
			{
				PROFILE_SCOPE( "bindless.init" );
				bindless.init( vkCtx.device );
			}
			{
				PROFILE_SCOPE( "textures.init" );
				textures.init( &vkCtx, &bindless );
			}
			pipelines.device    = vkCtx.device;
			pipelines.globalDsl = bindless.layout;
			{
				PROFILE_SCOPE( "text.init" );
				text.init( &vkCtx, &bindless, &textures, &pipelines, &drawImage,
					   { uint32_t( window.size.x ), uint32_t( window.size.y ) } );
				lines.init( &vkCtx, &pipelines, &drawImage, &depthImage );
				spheres.init( &vkCtx, &pipelines, &drawImage, &depthImage );
			}
			{
				PROFILE_SCOPE( "app::onInit" );
				onInit();
			}
		}
		cui::profiler_t::instance().dumpTree( "Startup Call Hierarchy" );
		if ( text.registerFont( "term", PROJECT_ROOT_DIR "/assets/codepage437.png" ) ) {
			text.addLayer( "termBg", "term" );
			text.addLayer( "termShadow", "term", { 2, 2 } );
			text.addLayer( "termFg", "term" );
			std::string bodyFont = "term";
			for ( const auto& [ fname, face ] : text.fonts ) {
				if ( fname != "term" ) {
					bodyFont = fname;
					break;
				}
			}
			text.addLayer( "termBody", bodyFont );
			text.addLayer( "termHi", "term" );
		}
		terminal.addCommand( { "quit", "exit" }, {}, [ this ]( args_t ) { running = false; }, "Exit Violet." );
		terminal.addCommand(
		    { "reloadShaders" }, {},
		    [ this ]( args_t ) {
			    vkDeviceWaitIdle( vkCtx.device );
			    pipelines.reinitialize();
			    terminal.logEvent( "SHADER", "Hot-reloaded all pipelines" );
			    terminal.logEvent( "SHADER", "Pipelines recompiled" );
		    },
		    "Hot-reload all Vulkan shaders." );
		bindKey( KEY_F9, "F9", "screenshot", "Capture swapchain display texture to captures/", [ this ]() { requestScreenshot(); } );
		bindKey( KEY_F10, "F10 / F12", "toggleConsole", "Open or close the Violet console", nullptr );
		bindKey( KEY_F11, "F11", "toggleFullscreen", "Toggle fullscreen window mode", [ this ]() { window.toggleFullscreen(); } );
		bindKey(
		    KEY_Y, "Shift+Y", "reloadShaders", "Hot-reload all Vulkan pipelines",
		    [ this ]() {
			    vkDeviceWaitIdle( vkCtx.device );
			    pipelines.reinitialize();
			    terminal.logEvent( "SHADER", "Hot-reloaded all pipelines" );
		    },
		    true );
		bindKey( KEY_ESCAPE, "Shift+Esc", "quit", "Exit the application", [ this ]() { running = false; }, true );

		terminal.addCommand(
		    { "screenshot" }, {}, [ this ]( args_t ) { requestScreenshot(); }, "Capture swapchain display texture to captures/." );
		terminal.logEvent( "INIT", fmt::format( "Violet Vulkan 1.3 ({}x{})", window.size.x, window.size.y ) );
		terminal.logStartupReport( vkCtx.gpuReport, cui::profiler_t::instance() );
		VIOLET_LOG( "Engine ready ? F10/F12 to open console" );
		return ( true );
	}

	void processEvents() {
		SDL_Event e;
		static float wheelAccum = 0.0f;
		while ( SDL_PollEvent( &e ) ) {
			if ( e.type == SDL_EVENT_MOUSE_WHEEL && terminal.active ) {
				ivec2 wsz = window.getSize();
				float wy  = e.wheel.mouse_y;
				if ( wsz.y > 0 && wy <= float( wsz.y ) * terminal.lastConsolePixelH ) {
					wheelAccum += e.wheel.y * 3.0f;
					int steps = int( wheelAccum );
					if ( steps != 0 ) {
						wheelAccum -= float( steps );
						int maxS	      = std::max( 0, int( terminal.history.size() ) - 4 );
						terminal.scrollOffset = std::clamp( terminal.scrollOffset + steps, 0, maxS );
					}
					continue;
				}
			}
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
		if ( acq == VK_ERROR_OUT_OF_DATE_KHR ) {
			resizePending = true;
			return;
		}

		drawExtent.width  = uint32_t( std::min( vkCtx.swapchainExtent.width, drawImage.extent.width ) * renderScale );
		drawExtent.height = uint32_t( std::min( vkCtx.swapchainExtent.height, drawImage.extent.height ) * renderScale );

		VkCommandBuffer cmd = frame.mainCmd;
		VK_CHECK( vkResetCommandBuffer( cmd, 0 ) );
		VkCommandBufferBeginInfo bi = vk::commandBufferBeginInfo( VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT );
		VK_CHECK( vkBeginCommandBuffer( cmd, &bi ) );

		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		if ( !pipelines.pipelines.empty() ) {
			VkPipelineLayout sharedLayout = pipelines.pipelines.begin()->second.layout;
			if ( sharedLayout != VK_NULL_HANDLE ) {
				vkCmdBindDescriptorSets( cmd, VK_PIPELINE_BIND_POINT_COMPUTE, sharedLayout, 0, 1, &bindless.descriptorSet, 0,
							 nullptr );
				vkCmdBindDescriptorSets( cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sharedLayout, 0, 1, &bindless.descriptorSet, 0,
							 nullptr );
			}
		}

		onRecord( cmd );
		terminal.draw( text );
		text.render( cmd, frame.descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );

		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
		vk::transitionImage( cmd, vkCtx.swapchainImages[ imgIdx ], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		allocatedBuffer_t shotStage{};
		uint32_t shotW = 0, shotH = 0;
		if ( screenshotPending && drawExtent.width > 0 && drawExtent.height > 0 ) {
			shotW		   = drawExtent.width;
			shotH		   = drawExtent.height;
			VkDeviceSize bytes = VkDeviceSize( shotW ) * shotH * 8;
			shotStage	   = vkCtx.createBuffer( bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU );
			VkBufferImageCopy reg{};
			reg.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			reg.imageSubresource.layerCount = 1;
			reg.imageExtent			= { shotW, shotH, 1 };
			vkCmdCopyImageToBuffer( cmd, drawImage.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shotStage.buffer, 1, &reg );
		}
		vk::copyImage( cmd, drawImage.image, vkCtx.swapchainImages[ imgIdx ], drawExtent, vkCtx.swapchainExtent );
		vk::transitionImage( cmd, vkCtx.swapchainImages[ imgIdx ], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR );
		VK_CHECK( vkEndCommandBuffer( cmd ) );

		const uint64_t sigVal		  = vkCtx.frameTimeline.advance();
		VkCommandBufferSubmitInfo cmdInfo = vk::commandBufferSubmitInfo( cmd );
		VkSemaphoreSubmitInfo waitInfo = vk::semaphoreSubmitInfo( VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, frame.swapchainSemaphore );
		VkSemaphoreSubmitInfo sigInfo  = vk::semaphoreSubmitInfo( VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, sigVal, vkCtx.frameTimeline.handle );
		VkSubmitInfo2 submit	       = vk::submitInfo( &cmdInfo, &sigInfo, &waitInfo );
		VK_CHECK( vkQueueSubmit2( vkCtx.graphicsQueue, 1, &submit, VK_NULL_HANDLE ) );

		if ( screenshotPending && shotW > 0 ) {
			vkQueueWaitIdle( vkCtx.graphicsQueue );
			saveDrawImagePng( shotStage, shotW, shotH );
			vkCtx.destroyBuffer( shotStage );
			screenshotPending = false;
		}

		VkPresentInfoKHR presentInfo{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
		presentInfo.swapchainCount = 1;
		presentInfo.pSwapchains	   = &vkCtx.swapchain;
		presentInfo.pImageIndices  = &imgIdx;
		VkResult pres		   = vkQueuePresentKHR( vkCtx.graphicsQueue, &presentInfo );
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
		spheres.shutdown();
		lines.shutdown();
		text.shutdown();
		pipelines.shutdown();
		textures.shutdown();
		destroyRenderTargets();
		bindless.shutdown( vkCtx.device );
		vkCtx.shutdown();
		window.shutdown();
		SDL_Quit();
	}
};

#endif
