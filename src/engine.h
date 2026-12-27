// =============================================================================
// engine.h - Core Engine Base & Application Boundary
//   - Separates low-level Vulkan/SDL plumbing from creative application code
//   - Owns window_t, inputHandler_t, vulkanContext_t, and pipelineManager_t
//   - Manages timeline-semaphore frame pacing, swapchain blits, and resize
//   - Exposes virtual hooks: onInit(), onUpdate(), onRecord(cmd), onShutdown()
// =============================================================================
#ifndef ENGINE_H
#define ENGINE_H

#include "adamUpsampler.h"
#include "capsuleRenderer.h"
#include "codeInspector.h"
#include "consoleUI.h"
#include "gpuProfiler.h"
#include "hyperbolicGraph.h"
#include "inputHandler.h"
#include "lineRenderer.h"
#include "prismRenderer.h"
#include "projectRegistry.h"
#include "sphereRenderer.h"
#include "terminal.h"
#include "textRenderer.h"
#include "util/systemCompat.h"
#include "vk/bindlessRegistry.h"
#include "vk/pipelineManager.h"
#include "vk/textureManager.h"
#include "vk/vulkanContext.h"
#include "win98Gui.h"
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

	capsuleRenderer_t capsules;
	prismRenderer_t prisms;
	sphereRenderer_t spheres;
	adamUpsampler_t adam;
	terminal_t terminal;
	gpuProfiler_t profiler;
	bool profileFramePending = false;
	bool profileFrameActive = false;
	bool screenshotPending = false;
	bool screenshotNoUi = false;
	bool showGuiInThumb = false;
	bool oneshotMode = false;
	std::string autoThumbOutPath;
	uint32_t autoThumbFrames = 18;
	int thumbCaptureW = 1024;
	int thumbCaptureH = 576;
	uint64_t lastScreenshotMs = 0;
	allocatedImage_t drawImage;
	allocatedImage_t accumImage;
	bool dofResetNeeded = true;
	uint32_t dofSampleCount = 0;
	int prevSelectedNode = -1;
	glm::quat prevWalrusRot = glm::quat( 1.0f, 0.0f, 0.0f, 0.0f );
	glm::vec3 prevWalrusFoc = glm::vec3( 0.0f );
	float prevWalrusScale = 0.0f;
	allocatedImage_t pickImage;
	allocatedImage_t depthImage;
	uint32_t depthBindlessId = bindless::INVALID_HANDLE;
	int debugViewToggleMode = 0;
	allocatedBuffer_t pickStage;
	bool pickPending = false;
	ivec2 pickPixel{ 0, 0 };
	walrusView_t walrus;
	codeInspector_t codeInspector;
	win98Manager_t gui;
	VkExtent2D drawExtent = { 0, 0 };
	float renderScale = 0.5f;
	bool running = true;
	bool resizePending = false;

	virtual void onInit() {}
	virtual void onUpdate( float dt ) {}
	virtual void onRecord( VkCommandBuffer cmd ) {}
	virtual void onShutdown() {}
	virtual ~engineBase_t() = default;

	uint32_t genSeed() {
		static thread_local std::mt19937 rng( std::random_device{}() );
		return ( std::uniform_int_distribution< uint32_t >{}( rng ) );
	}

	VkExtent2D scaledExtent( uint32_t w, uint32_t h ) const { return { std::max( 1u, uint32_t( std::round( float( w ) * renderScale ) ) ), std::max( 1u, uint32_t( std::round( float( h ) * renderScale ) ) ) }; }
	void createRenderTargets( uint32_t winW, uint32_t winH ) {
		const VkExtent2D sc = scaledExtent( winW, winH );
		const uint32_t w = sc.width, h = sc.height;
		pickImage = vkCtx.createImage( { w, h, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT, "Pick Image" );
		if ( pickStage.buffer == VK_NULL_HANDLE ) pickStage = vkCtx.createBuffer( 128, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU, "PickStage" );
		drawImage = vkCtx.createImage( { w, h, 1 }, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, "Draw Image" );
		depthImage = vkCtx.createImage( { w, h, 1 }, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "Depth Image" );
		if ( bindless.layout != VK_NULL_HANDLE ) depthBindlessId = bindless.registerSampledImage( depthImage.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		vkCtx.immediateSubmit( [ & ]( VkCommandBuffer cmd ) {
			accumImage = vkCtx.createImage( { w, h, 1 }, VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT, "Accum Image" );
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
			vk::transitionImage( cmd, accumImage, VK_IMAGE_LAYOUT_GENERAL );
			dofResetNeeded = true;
			vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
			VkClearColorValue zeroPick{};
			VkImageSubresourceRange pickRng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
			vkCmdClearColorImage( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zeroPick, 1, &pickRng );
			vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
			vk::transitionImage( cmd, depthImage, VK_IMAGE_LAYOUT_GENERAL, true );
		} );
	}

	void destroyRenderTargets() {
		vkCtx.destroyImage( drawImage );
		vkCtx.destroyImage( accumImage );
		vkCtx.destroyImage( pickImage );
		if ( depthBindlessId != bindless::INVALID_HANDLE ) {
			bindless.unregisterSampledImage( depthBindlessId );
			depthBindlessId = bindless::INVALID_HANDLE;
		}
		vkCtx.destroyImage( depthImage );
	}

	void bindKey( int key, const std::string& chord, const std::string& action, const std::string& desc, std::function< void() > fn, bool shift = false ) { terminal.registerBind( key, shift, chord, action, desc, std::move( fn ) ); }

	void samplePick( VkCommandBuffer cmd, ivec2 pixel ) {
		if ( pickStage.buffer == VK_NULL_HANDLE || drawExtent.width == 0 || drawExtent.height == 0 ) return;
		vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
		VkBufferImageCopy reg{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { std::clamp( pixel.x, 0, int( drawExtent.width ) - 1 ), std::clamp( pixel.y, 0, int( drawExtent.height ) - 1 ), 0 }, { 1, 1, 1 } };
		vkCmdCopyImageToBuffer( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pickStage.buffer, 1, &reg );
		vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		VkClearColorValue zeroPick{};
		VkImageSubresourceRange pickRng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zeroPick, 1, &pickRng );
		vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
	}

	bool wantCaptureKeyboard() const { return terminal.active || gui.wantCaptureKeyboard(); }
	bool wantCaptureMouse() const { return terminal.active || gui.wantCaptureMouse( input.getMousePos() ); }

	uint32_t getPickedId() const {
		uint32_t out = 0u;
		if ( pickStage.info.pMappedData ) std::memcpy( &out, pickStage.info.pMappedData, sizeof( uint32_t ) );
		return ( out );
	}

	void requestScreenshot( bool noUi = false ) {
		screenshotNoUi = noUi;
		uint64_t now = SDL_GetTicks();
		if ( screenshotPending || ( now - lastScreenshotMs ) < 350 ) return;
		screenshotPending = true;
		lastScreenshotMs = now;
	}

	void saveDrawImagePng( allocatedBuffer_t& stage, uint32_t w, uint32_t h ) {
		std::filesystem::path dir = std::filesystem::path( PROJECT_ROOT_DIR ) / "captures";
		std::error_code ec;
		std::filesystem::create_directories( dir, ec );
		std::time_t now = std::time( nullptr );
		std::tm tm = agnosticLocaltime( now );
		char buf[ 64 ];
		std::strftime( buf, sizeof( buf ), "violet_%Y%m%d_%H%M%S.png", &tm );
		std::filesystem::path out = dir / buf;

		void* mapped = stage.info.pMappedData;
		bool didMap = false;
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
			float v = std::clamp( glm::unpackHalf1x16( src[ i ] ), 0.f, 1.f );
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
		terminal.activeProjectName = ( title && *title ) ? title : "Demo";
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
				terminal.addCvar( "r_filterLinear", cvarType_e::BOOL, "Use linear filtering when scaling output (false = nearest)" );
				terminal.cvars[ "r_filterLinear" ].data.x = 1.0f;
				terminal.addCvar( "r_scale", cvarType_e::FLOAT, "Framebuffer resolution scale multiplier (0.10 - 2.00)" );
				terminal.cvars[ "r_scale" ].data.x = 0.5f;
				input.coordScale = 0.5f;
				terminal.cvarCallbacks[ "r_scale" ] = [ this ]( const var_t& v ) {
					float s = std::clamp( v.data.x, 0.10f, 2.00f );
					terminal.cvars[ "r_scale" ].data.x = s;
					if ( std::abs( s - renderScale ) > 1e-4f ) {
						renderScale = s;
						input.coordScale = s;
						resizePending = true;
					}
				};
				terminal.addCvar( "con_height", cvarType_e::FLOAT, "Console screen height fraction (0.15 - 0.95)" );
				terminal.cvars[ "con_height" ].data.x = 0.48f;
				terminal.addCvar( "con_alpha", cvarType_e::FLOAT, "Console background opacity (0.15 - 1.0)" );
				terminal.cvars[ "con_alpha" ].data.x = 1.0f;
				terminal.addCvar( "con_font", cvarType_e::STRING, "Active terminal body font (codepage437, fatFont, tinyFont)" );
				terminal.cvars[ "con_font" ].stringData = "codepage437";
				terminal.addCvar( "spring_walrus", cvarType_e::FLOAT, "Walrus spring stiffness" );
				terminal.cvars[ "spring_walrus" ].data.x = 26.0f;
				terminal.addCvar( "damping_walrus", cvarType_e::FLOAT, "Walrus spring damping" );
				terminal.cvars[ "damping_walrus" ].data.x = 7.2f;
				terminal.addCvar( "nodeScale_walrus", cvarType_e::FLOAT, "Walrus base node scale" );
				terminal.cvars[ "nodeScale_walrus" ].data.x = 1.0f;
				terminal.addCvar( "dof_enable", cvarType_e::BOOL, "Enable multi-frame jittered Depth of Field" );
				terminal.cvars[ "dof_enable" ].data.x = 1.0f;
				terminal.addCvar( "dof_aperture", cvarType_e::FLOAT, "DoF lens aperture intensity (0.0 - 0.25)" );
				terminal.cvars[ "dof_aperture" ].data.x = 0.014f;
				terminal.addCvar( "dof_focusZ", cvarType_e::FLOAT, "DoF focal plane Z depth (-1.0 to 1.0)" );
				terminal.cvars[ "dof_focusZ" ].data.x = 0.0f;
				terminal.addCvar( "dof_maxSamples", cvarType_e::INT, "Max progressive DoF accumulation frames (1 - 512)" );
				terminal.cvars[ "dof_maxSamples" ].data.x = 64.0f;
				auto addColCvar = [ & ]( const char* name, glm::ivec3 def, const char* desc ) {
					terminal.addCvar( name, cvarType_e::IVEC3, desc );
					terminal.cvars[ name ].data = glm::vec4( float( def.x ), float( def.y ), float( def.z ), 1.0f );
				};
				addColCvar( "colBg_walrus", { 16, 12, 26 }, "Inspector panel background RGB" );
				addColCvar( "colBorder_walrus", { 135, 95, 220 }, "Inspector panel border RGB" );
				addColCvar( "colHeader_walrus", { 220, 195, 255 }, "Inspector header title RGB" );
				addColCvar( "colMeta_walrus", { 175, 225, 255 }, "Inspector metadata RGB" );
				addColCvar( "colText_walrus", { 228, 222, 242 }, "Inspector source text RGB" );
				addColCvar( "colLineNum_walrus", { 105, 92, 140 }, "Inspector line number RGB" );
				addColCvar( "colKeyword_walrus", { 213, 60, 106 }, "Syntax highlight keyword RGB" );
				addColCvar( "colType_walrus", { 165, 135, 255 }, "Syntax highlight type RGB" );
				addColCvar( "colString_walrus", { 255, 130, 116 }, "Syntax highlight string/char RGB" );
				addColCvar( "colComment_walrus", { 115, 105, 145 }, "Syntax highlight comment RGB" );
				addColCvar( "colNumber_walrus", { 130, 225, 245 }, "Syntax highlight numeric literal RGB" );
				addColCvar( "colPreproc_walrus", { 245, 200, 110 }, "Syntax highlight preprocessor RGB" );
				terminal.loadYaml( PROJECT_ROOT_DIR "/violet.yaml" );
				if ( width <= 0 ) width = int( terminal.cvars[ "r_width" ].data.x );
				if ( height <= 0 ) height = int( terminal.cvars[ "r_height" ].data.x );
				PROFILE_SCOPE( "SDL_Init & Window" );
				if ( !SDL_Init( SDL_INIT_VIDEO ) || !window.init( title, width, height, 50, !autoThumbOutPath.empty() ) ) return ( false );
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
				if ( depthImage.imageView[ 0 ] != VK_NULL_HANDLE && depthBindlessId == bindless::INVALID_HANDLE ) depthBindlessId = bindless.registerSampledImage( depthImage.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
			}
			{
				PROFILE_SCOPE( "textures.init" );
				textures.init( &vkCtx, &bindless );
				walrus.folderTexId = textures.loadPNG( "walrusFolder", PROJECT_ROOT_DIR "/assets/folderIcon.png" );
			}
			pipelines.device = vkCtx.device;
			pipelines.globalDsl = bindless.layout;
			profiler.init( vkCtx.device, vkCtx.timestampPeriod );
			pipelines.onBeginPass = [ this ]( VkCommandBuffer c, const std::string& n ) { return profiler.beginPass( c, n ); };
			pipelines.onEndPass = [ this ]( VkCommandBuffer c, int i ) { profiler.endPass( c, i ); };
			{
				PROFILE_SCOPE( "text.init" );
				text.init( &vkCtx, &bindless, &textures, &pipelines, &drawImage, { drawImage.extent.width, drawImage.extent.height } );
				lines.init( &vkCtx, &pipelines, &drawImage, &depthImage, &pickImage );

				capsules.init( &vkCtx, &pipelines, &drawImage, &depthImage, &pickImage );
				prisms.init( &vkCtx, &pipelines, &drawImage, &depthImage, &pickImage );
				spheres.init( &vkCtx, &pipelines, &drawImage, &depthImage, &pickImage );
				adam.init( &vkCtx, &pipelines, &bindless, &drawImage );
				gui.init( &vkCtx, &pipelines, &text, &drawImage, &pickImage, &depthImage );
				{
					computeConfig_t dofCfg{};
					dofCfg.name = "Core_DofAccum";
					dofCfg.shaderPath = PROJECT_ROOT_DIR "/shaders/core/dofAccum.comp";
					dofCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &drawImage ); } }, { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &accumImage ); } } };
					pipelines.add( dofCfg );
					{
						computeConfig_t dbgCfg{};
						dbgCfg.name = "Core_DebugView";
						dbgCfg.shaderPath = PROJECT_ROOT_DIR "/shaders/core/debugView.comp";
						dbgCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &drawImage ); } }, { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &pickImage ); } } };
						pipelines.add( dbgCfg );
					}
				}
			}
			{
				PROFILE_SCOPE( "app::onInit" );
				onInit();
			}
		}
		cui::profiler_t::instance().dumpTree( "Startup Call Hierarchy" );
		if ( text.registerFont( "term", PROJECT_ROOT_DIR "/assets/codepage437.png" ) ) {
			std::string bodyFont = "term";
			for ( const auto& [ fname, face ] : text.fonts ) {
				if ( fname != "term" ) {
					bodyFont = fname;
					break;
				}
			}
			text.addLayer( "toastBg", "term", { 0, 0 }, 100 );
			text.addLayer( "toastShadow", "term", { 2, 2 }, 101 );
			text.addLayer( "toastFg", "term", { 0, 0 }, 102 );
			text.addLayer( "toastBody", bodyFont, { 0, 0 }, 103 );
			text.addLayer( "demoCodeBg", "term", { 0, 0 }, 30 );
			text.addLayer( "demoCodeFg", "term", { 0, 0 }, 31 );
			text.addLayer( "toastHi", "term", { 0, 0 }, 104 );
			text.addLayer( "profBg", "term", { 0, 0 }, 110 );
			text.addLayer( "profFg", "term", { 0, 0 }, 111 );
			text.addLayer( "profHi", "term", { 0, 0 }, 112 );
			text.addLayer( "termBg", "term", { 0, 0 }, 200 );
			text.addLayer( "termShadow", "term", { 2, 2 }, 201 );
			text.addLayer( "termFg", "term", { 0, 0 }, 202 );
			text.addLayer( "termBody", bodyFont, { 0, 0 }, 203 );
			text.addLayer( "termHi", "term", { 0, 0 }, 204 );

			if ( text.registerFont( "tiny", PROJECT_ROOT_DIR "/assets/tinyFont.png" ) ) {
				text.addLayer( "walrusLabelBg", "term" );
				text.addLayer( "walrusLabel", "term" );
			}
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
		bindKey( KEY_F1, "Shift+F1", "debugLinear", "Toggle Linear Color debug view (hold F1 momentary)", [ this ]() { debugViewToggleMode = ( debugViewToggleMode == 1 ) ? 0 : 1; }, true );
		bindKey( KEY_F2, "Shift+F2", "debugDepth", "Toggle Depth buffer debug view (hold F2 momentary)", [ this ]() { debugViewToggleMode = ( debugViewToggleMode == 2 ) ? 0 : 2; }, true );
		bindKey( KEY_F3, "Shift+F3", "debugPick", "Toggle Hashed Picking ID debug view (hold F3 momentary)", [ this ]() { debugViewToggleMode = ( debugViewToggleMode == 3 ) ? 0 : 3; }, true );
		bindKey( KEY_F7, "F7", "toggleProfiler", "Toggle LegitProfiler GPU/CPU overlay", [ this ]() { profiler.visible = !profiler.visible; } );
		bindKey( KEY_F8, "F8", "profileFrame", "Profile one full simulation + render frame", [ this ]() { profileFramePending = true; } );
		bindKey( KEY_F9, "F9", "screenshot", "Capture swapchain display texture to captures/", [ this ]() { requestScreenshot( false ); } );
		bindKey( KEY_F9, "Shift+F9", "screenshotClean", "Capture scene without UI overlays to captures/", [ this ]() { requestScreenshot( true ); }, true );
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
		bindKey(
		    KEY_M, "Shift+M", "launcher", "Return to the Violet Project Launcher",
		    [ this ]() {
			    projectRegistry_t::instance().requestSwitch( "Launcher" );
			    running = false;
		    },
		    true );
		terminal.addCommand(
		    { "launcher" }, {},
		    [ this ]( args_t ) {
			    projectRegistry_t::instance().requestSwitch( "Launcher" );
			    running = false;
		    },
		    "Return to the Violet Project Launcher menu." );
		terminal.addCommand(
		    { "project" }, { { "name", cvarType_e::STRING, "Target project name." } },
		    [ this ]( args_t args ) {
			    std::string targetName = args[ "name" ].stringData;
			    if ( projectRegistry_t::instance().findEntry( targetName ) ) {
				    projectRegistry_t::instance().requestSwitch( targetName );
				    running = false;
			    } else {
				    VIOLET_ERR( "Unknown project: {}", targetName );
			    }
		    },
		    "Switch to another registered project." );
		terminal.addCommand(
		    { "projects" }, {},
		    []( args_t ) {
			    for ( const auto& entry : projectRegistry_t::instance().entries ) {
				    VIOLET_LOG( "  {} - {}", entry.name, entry.description );
			    }
		    },
		    "List all registered projects in Violet.exe." );

		terminal.addCommand(
		    { "walrus" }, {},
		    [ this ]( args_t ) {
			    if ( walrus.open( PROJECT_ROOT_DIR, walrusMode_e::SOURCE_LINES, true ) ) {
				    VIOLET_LOG( "Walrus opened ({} nodes) - Press F10/F12 to hide console", walrus.nodes.size() );
			    }
		    },
		    "Visualize engine source tree in 3D hyperbolic space." );
		terminal.addCommand(
		    { "treePath" }, { { "path", cvarType_e::STRING, "Root directory path." } },
		    [ this ]( args_t args ) {
			    std::string p = args[ "path" ].stringData;
			    if ( walrus.open( p, walrusMode_e::SOURCE_LINES, false ) )
				    VIOLET_LOG( "Walrus source tree: {}", p );
			    else
				    VIOLET_ERR( "Path not found: {}", p );
		    },
		    "Visualize source/text files at <path> scaled by line count." );
		terminal.addCommand(
		    { "treeFiles" }, { { "path", cvarType_e::STRING, "Root directory path." } },
		    [ this ]( args_t args ) {
			    std::string p = args[ "path" ].stringData;
			    if ( walrus.open( p, walrusMode_e::ALL_FILES_BYTES, false ) )
				    VIOLET_LOG( "Walrus file tree: {}", p );
			    else
				    VIOLET_ERR( "Path not found: {}", p );
		    },
		    "Visualize directory tree at <path> scaled by file size." );
		terminal.addCommand( { "treeClose" }, {}, [ this ]( args_t ) { walrus.active = false; }, "Close Walrus visualizer." );
		terminal.addCommand( { "screenshot" }, {}, [ this ]( args_t ) { requestScreenshot(); }, "Capture swapchain display texture to captures/." );
		terminal.addCommand(
		    { "filter" }, { { "mode", cvarType_e::STRING, "Output blit filter: nearest or linear." } },
		    [ this ]( args_t args ) {
			    std::string m = args[ "mode" ].stringData;
			    for ( char& ch : m )
				    ch = char( std::tolower( static_cast< unsigned char >( ch ) ) );
			    if ( m == "linear" || m == "1" || m == "true" ) {
				    terminal.setCvarFromString( "r_filterLinear", "true", true );
				    VIOLET_LOG( "Output filter -> LINEAR" );
			    } else if ( m == "nearest" || m == "0" || m == "false" ) {
				    terminal.setCvarFromString( "r_filterLinear", "false", true );
				    VIOLET_LOG( "Output filter -> NEAREST" );
			    } else {
				    VIOLET_ERR( "Usage: filter <nearest|linear>" );
			    }
		    },
		    "Set output swapchain scaling filter (nearest or linear)." );
		terminal.addCommand(
		    { "rescale" }, { { "scale", cvarType_e::FLOAT, "Resolution multiplier (e.g. 0.5, 0.75, 1.0, 1.5)." } },
		    [ this ]( args_t args ) {
			    float s = std::clamp( args[ "scale" ].data.x, 0.10f, 2.00f );
			    terminal.setCvarFromString( "r_scale", fmt::format( "{:.4f}", s ), true );
			    VIOLET_LOG( "Resolution scale -> {:.2f}x ({}x{})", s, uint32_t( std::round( window.size.x * s ) ), uint32_t( std::round( window.size.y * s ) ) );
		    },
		    "Scale internal framebuffer resolution by a floating-point factor." );
		terminal.logEvent( "INIT", fmt::format( "Violet Vulkan 1.3 ({}x{})", window.size.x, window.size.y ) );
		terminal.logStartupReport( vkCtx.gpuReport, cui::profiler_t::instance() );
		VIOLET_LOG( "Engine ready - F10/F12 to open console" );
		return ( true );
	}

	void processEvents() {
		SDL_Event e;
		static float wheelAccum = 0.0f;
		while ( SDL_PollEvent( &e ) ) {
			if ( e.type == SDL_EVENT_MOUSE_WHEEL && terminal.active ) {
				ivec2 wsz = window.getSize();
				float wy = e.wheel.mouse_y;
				if ( wsz.y > 0 && wy <= float( wsz.y ) * terminal.lastConsolePixelH ) {
					wheelAccum += e.wheel.y * 3.0f;
					int steps = int( wheelAccum );
					if ( steps != 0 ) {
						wheelAccum -= float( steps );
						int maxS = std::max( 0, int( terminal.history.size() ) - 4 );
						terminal.scrollOffset = std::clamp( terminal.scrollOffset + steps, 0, maxS );
					}
					continue;
				}
			}
			if ( e.type == SDL_EVENT_QUIT ) running = false;
			if ( e.type == SDL_EVENT_WINDOW_RESIZED ) resizePending = true;
			if ( e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && ( e.key.scancode == SDL_SCANCODE_F10 ) ) {
				terminal.toggle();
			}
			input.processEvent( e );
		}
		input.update();
		terminal.update( input );
		const bool captureKbd = wantCaptureKeyboard();
		for ( const auto& b : terminal.keybinds ) {
			if ( !b.fn ) continue;
			const bool isFunctionKey = ( b.key >= KEY_F1 && b.key <= KEY_F12 );
			if ( captureKbd && !isFunctionKey && !( b.key == KEY_ESCAPE && b.shift ) ) continue;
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
		vkCtx.destroyBuffer( pickStage );
		pickStage = {};
		input.coordScale = renderScale;
		createRenderTargets( uint32_t( sz.x ), uint32_t( sz.y ) );
		if ( auto* sh = text.getLayer( "termShadow" ) ) sh->stopWorkers();
		text.resize( { drawImage.extent.width, drawImage.extent.height } );
		terminal.bannerDirty = true;
		if ( terminal.cvars.isValid( "r_width" ) ) terminal.cvars[ "r_width" ].data.x = float( sz.x );
		if ( terminal.cvars.isValid( "r_height" ) ) terminal.cvars[ "r_height" ].data.x = float( sz.y );
		resizePending = false;
	}

	void drawFrame() {
		PROFILE_SCOPE( "drawFrame" );
		const uint64_t waitVal = ( vkCtx.frameNumber >= FRAME_OVERLAP ) ? ( vkCtx.frameNumber - FRAME_OVERLAP + 1 ) : 0;
		{
			PROFILE_SCOPE( "frameTimeline.wait (GPU)" );
			vkCtx.frameTimeline.wait( vkCtx.device, waitVal );
		}

		auto& frame = vkCtx.currentFrame();
		frame.deletionQueue.flush();
		frame.descriptors.clearPools( vkCtx.device );

		uint32_t imgIdx = 0;
		VkResult acq = vkAcquireNextImageKHR( vkCtx.device, vkCtx.swapchain, UINT64_MAX, frame.swapchainSemaphore, VK_NULL_HANDLE, &imgIdx );
		if ( acq == VK_ERROR_OUT_OF_DATE_KHR ) {
			resizePending = true;
			return;
		}

		drawExtent = { drawImage.extent.width, drawImage.extent.height };

		VkCommandBuffer cmd = frame.mainCmd;
		VK_CHECK( vkResetCommandBuffer( cmd, 0 ) );
		VkCommandBufferBeginInfo bi = vk::commandBufferBeginInfo( VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT );
		VK_CHECK( vkBeginCommandBuffer( cmd, &bi ) );
		profiler.beginFrame( cmd, vkCtx.frameNumber );

		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		VkClearColorValue zeroPick{};
		VkImageSubresourceRange pickRng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zeroPick, 1, &pickRng );
		vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
		if ( !pipelines.pipelines.empty() ) {
			VkPipelineLayout sharedLayout = pipelines.pipelines.begin()->second.layout;
			if ( sharedLayout != VK_NULL_HANDLE ) {
				vkCmdBindDescriptorSets( cmd, VK_PIPELINE_BIND_POINT_COMPUTE, sharedLayout, 0, 1, &bindless.descriptorSet, 0, nullptr );
				vkCmdBindDescriptorSets( cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sharedLayout, 0, 1, &bindless.descriptorSet, 0, nullptr );
			}
		}

		onRecord( cmd );
		if ( walrus.active ) {
			vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
			vk::syncImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
			vk::syncImage( cmd, depthImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, true );
			VkClearValue cClr{};
			cClr.color = { { 0.0f, 0.0f, 0.0f, 1.0f } };
			VkClearValue pClr{};
			pClr.color.uint32[ 0 ] = 0u;
			VkClearValue dClr{};
			dClr.depthStencil = { 0.0f, 0 };
			VkRenderingAttachmentInfo cAtts[ 2 ] = { vk::attachmentInfo( drawImage.imageView[ 0 ], &cClr ), vk::attachmentInfo( pickImage.imageView[ 0 ], &pClr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ) };
			VkRenderingAttachmentInfo dAtt = vk::attachmentInfo( depthImage.imageView[ 0 ], &dClr, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL );
			VkRenderingInfo ri = vk::renderingInfo( drawExtent, cAtts, &dAtt );
			ri.colorAttachmentCount = 2;
			vkCmdBeginRendering( cmd, &ri );
			vkCmdEndRendering( cmd );

			uint32_t s = genSeed(), f = uint32_t( vkCtx.frameNumber );
			bool dofOn = terminal.cvars.isValid( "dof_enable" ) && ( terminal.cvars[ "dof_enable" ].data.x != 0.0f );
			float dofAp = dofOn && terminal.cvars.isValid( "dof_aperture" ) ? terminal.cvars[ "dof_aperture" ].data.x : 0.0f;
			float dofFocZ = terminal.cvars.isValid( "dof_focusZ" ) ? terminal.cvars[ "dof_focusZ" ].data.x : 0.0f;
			int maxSamples = terminal.cvars.isValid( "dof_maxSamples" ) ? std::clamp( int( terminal.cvars[ "dof_maxSamples" ].data.x ), 1, 512 ) : 64;

			lines.render( cmd, frame.descriptors, drawExtent, s, f );
			capsules.render( cmd, frame.descriptors, drawExtent, s, f, dofAp, dofFocZ );
			spheres.render( cmd, frame.descriptors, drawExtent, walrus.folderTexId, f, dofAp, dofFocZ );

			if ( !terminal.active ) {
				walrus.drawGraphLabels( text, f, dofAp, dofFocZ );
				auto* lblBg = text.getLayer( "walrusLabelBg" );
				auto* lbl = text.getLayer( "walrusLabel" );
				if ( lblBg ) lblBg->visible = true;
				if ( lbl ) lbl->visible = true;
				if ( lbl || lblBg ) {
					vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
					bool otherVis[ 10 ] = {};
					const char* names[ 10 ] = { "termBg", "termShadow", "termFg", "termBody", "termHi", "toastBg", "toastShadow", "toastFg", "toastBody", "toastHi" };
					for ( int i = 0; i < 10; ++i ) {
						if ( auto* l = text.getLayer( names[ i ] ) ) {
							otherVis[ i ] = l->visible;
							l->visible = false;
						}
					}
					text.render( cmd, frame.descriptors, drawExtent, s, f );
					for ( int i = 0; i < 10; ++i )
						if ( auto* l = text.getLayer( names[ i ] ) ) l->visible = otherVis[ i ];
					if ( lblBg ) lblBg->visible = false;
					if ( lbl ) lbl->visible = false;
				}
			}

			if ( dofOn && dofAp > 1e-5f ) {
				if ( auto* dofPipe = pipelines.get( "Core_DofAccum" ) ) {
					bool camMoved = walrus.dragging || ( walrus.activeGizmo != 0 ) || ( walrus.selectedNode != prevSelectedNode ) || ( glm::length( walrus.focus - prevWalrusFoc ) > 1e-4f ) || ( std::abs( walrus.sphereScale - prevWalrusScale ) > 1e-4f ) || ( std::abs( glm::dot( walrus.orientation, prevWalrusRot ) ) < 0.99999f );
					if ( dofResetNeeded || camMoved ) {
						dofSampleCount = 0;
						dofResetNeeded = false;
					}
					prevSelectedNode = walrus.selectedNode;
					prevWalrusFoc = walrus.focus;
					prevWalrusScale = walrus.sphereScale;
					prevWalrusRot = walrus.orientation;

					float alpha = 1.0f / float( dofSampleCount + 1u );
					uint32_t alphaBits = 0u;
					std::memcpy( &alphaBits, &alpha, sizeof( uint32_t ) );
					dofPipe->pushConstants.param0 = alphaBits;
					dofPipe->pushConstants.param1 = ( dofSampleCount == 0u ) ? 1u : 0u;
					dofPipe->computeCfg.dispatch = [ ext = drawExtent ]( VkCommandBuffer c ) { vkCmdDispatch( c, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1u ); };
					dofPipe->invoke( cmd, vkCtx.device, frame.descriptors, s, f );
					if ( dofSampleCount + 1u < uint32_t( maxSamples ) ) dofSampleCount++;
				}
			} else {
				dofResetNeeded = true;
				dofSampleCount = 0;
			}

			if ( !terminal.active && pickStage.buffer != VK_NULL_HANDLE && drawExtent.width > 0 && drawExtent.height > 0 ) {
				vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
				VkBufferImageCopy reg{};
				reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
				reg.imageOffset = { std::clamp( pickPixel.x, 0, int( drawExtent.width ) - 1 ), std::clamp( pickPixel.y, 0, int( drawExtent.height ) - 1 ), 0 };
				reg.imageExtent = { 1, 1, 1 };
				vkCmdCopyImageToBuffer( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pickStage.buffer, 1, &reg );
				vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
				VkClearColorValue zeroPick{};
				VkImageSubresourceRange pickRng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
				vkCmdClearColorImage( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zeroPick, 1, &pickRng );
				vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
			}
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		}
		VkExtent2D fullExtent{ drawImage.extent.width, drawImage.extent.height };
		if ( drawExtent.width < fullExtent.width || drawExtent.height < fullExtent.height ) {
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			vk::transitionImage( cmd, accumImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
			vk::copyImage( cmd, drawImage.image, accumImage.image, drawExtent, fullExtent, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_FILTER_NEAREST );
			vk::transitionImage( cmd, accumImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
			vk::copyImage( cmd, accumImage.image, drawImage.image, fullExtent, fullExtent, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_FILTER_NEAREST );
			vk::transitionImage( cmd, accumImage, VK_IMAGE_LAYOUT_GENERAL );
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		}
		allocatedBuffer_t shotStage{};
		uint32_t shotW = 0, shotH = 0;
		auto enqueueShotCopy = [ & ]() {
			shotW = fullExtent.width;
			shotH = fullExtent.height;
			shotStage = vkCtx.createBuffer( VkDeviceSize( shotW ) * shotH * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU );
			VkBufferImageCopy reg{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { shotW, shotH, 1 } };
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			vkCmdCopyImageToBuffer( cmd, drawImage.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shotStage.buffer, 1, &reg );
		};
		const bool hideUiThisFrame = ( screenshotPending && screenshotNoUi );
		if ( !hideUiThisFrame && ( autoThumbOutPath.empty() || showGuiInThumb ) ) gui.render( cmd, frame, fullExtent, genSeed(), uint32_t( vkCtx.frameNumber ), terminal.active );
		if ( !walrus.active && !terminal.active && pickStage.buffer != VK_NULL_HANDLE && fullExtent.width > 0 && fullExtent.height > 0 ) {
			vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			ivec2 mp = input.getMousePos();
			VkBufferImageCopy reg{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { std::clamp( mp.x, 0, int( fullExtent.width ) - 1 ), std::clamp( mp.y, 0, int( fullExtent.height ) - 1 ), 0 }, { 1, 1, 1 } };
			vkCmdCopyImageToBuffer( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pickStage.buffer, 1, &reg );
			vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
		}
		codeInspector.update( input, wantCaptureKeyboard() );
		if ( !hideUiThisFrame ) {
			if ( autoThumbOutPath.empty() ) codeInspector.draw( text, walrus );
			if ( profiler.visible && !terminal.active && input.getState4( KEY_P ) == KEYSTATE_RISING ) profiler.paused = !profiler.paused;
			profiler.draw( text );
			if ( walrus.active ) walrus.drawOverlayHUD( text );
		}

		int activeDebugMode = debugViewToggleMode;
		{
			const bool* ks = SDL_GetKeyboardState( nullptr );
			if ( !input.shiftHeld() && ks ) {
				if ( ks[ SDL_SCANCODE_F1 ] )
					activeDebugMode = 1;
				else if ( ks[ SDL_SCANCODE_F2 ] )
					activeDebugMode = 2;
				else if ( ks[ SDL_SCANCODE_F3 ] )
					activeDebugMode = 3;
			}
		}

		if ( activeDebugMode > 0 ) {
			bool termVis[ 5 ] = {};
			const char* termNames[ 5 ] = { "termBg", "termShadow", "termFg", "termBody", "termHi" };
			for ( int i = 0; i < 5; ++i ) {
				if ( auto* l = text.getLayer( termNames[ i ] ) ) {
					termVis[ i ] = l->visible;
					l->visible = false;
				}
			}
			text.render( cmd, frame.descriptors, fullExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );

			if ( auto* dbgPipe = pipelines.get( "Core_DebugView" ) ) {
				vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
				vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_GENERAL );
				if ( activeDebugMode == 2 ) vk::transitionImage( cmd, depthImage, VK_IMAGE_LAYOUT_GENERAL, true );
				dbgPipe->pushConstants.param0 = uint32_t( activeDebugMode );
				dbgPipe->pushConstants.param1 = depthBindlessId;
				dbgPipe->computeCfg.dispatch = [ ext = fullExtent ]( VkCommandBuffer c ) { vkCmdDispatch( c, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1u ); };
				dbgPipe->invoke( cmd, vkCtx.device, frame.descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
				vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
				vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
			}

			std::vector< bool > allVis( text.layers.size(), false );
			for ( size_t li = 0; li < text.layers.size(); ++li ) {
				allVis[ li ] = text.layers[ li ]->visible;
				text.layers[ li ]->visible = false;
			}
			for ( int i = 0; i < 5; ++i ) {
				if ( auto* l = text.getLayer( termNames[ i ] ) ) l->visible = termVis[ i ];
			}
			if ( autoThumbOutPath.empty() ) terminal.draw( text );
			text.render( cmd, frame.descriptors, fullExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
			for ( size_t li = 0; li < text.layers.size(); ++li ) {
				text.layers[ li ]->visible = allVis[ li ];
			}
		} else if ( !hideUiThisFrame ) {
			if ( autoThumbOutPath.empty() ) terminal.draw( text );
			text.render( cmd, frame.descriptors, fullExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
		}
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
		vk::transitionImage( cmd, vkCtx.swapchainImages[ imgIdx ], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		if ( screenshotPending && shotW == 0 && fullExtent.width > 0 && fullExtent.height > 0 ) enqueueShotCopy();
		vk::copyImage( cmd, drawImage.image, vkCtx.swapchainImages[ imgIdx ], fullExtent, vkCtx.swapchainExtent, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, ( terminal.cvars.isValid( "r_filterLinear" ) && terminal.cvars[ "r_filterLinear" ].data.x != 0.0f ) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST );
		vk::transitionImage( cmd, vkCtx.swapchainImages[ imgIdx ], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR );
		VK_CHECK( vkEndCommandBuffer( cmd ) );

		const uint64_t sigVal = vkCtx.frameTimeline.advance();
		VkCommandBufferSubmitInfo cmdInfo = vk::commandBufferSubmitInfo( cmd );
		VkSemaphoreSubmitInfo waitInfo = vk::semaphoreSubmitInfo( VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, frame.swapchainSemaphore );
		VkSemaphoreSubmitInfo sigInfo = vk::semaphoreSubmitInfo( VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, sigVal, vkCtx.frameTimeline.handle );
		VkSubmitInfo2 submit = vk::submitInfo( &cmdInfo, &sigInfo, &waitInfo );
		VK_CHECK( vkQueueSubmit2( vkCtx.graphicsQueue, 1, &submit, VK_NULL_HANDLE ) );

		if ( walrus.active && !terminal.active && pickStage.info.pMappedData ) {
			vkQueueWaitIdle( vkCtx.graphicsQueue );
			uint32_t pickedId = 0, pickGrad = 0;
			if ( pickStage.info.pMappedData ) {
				uint32_t pair[ 2 ] = { 0u, 0u };
				std::memcpy( pair, pickStage.info.pMappedData, sizeof( pair ) );
				pickedId = pair[ 0 ];
				pickGrad = pair[ 1 ];
			}
			int lblHit = walrus.hitTestLabel( input.getMousePos() );
			if ( pickPending ) {
				if ( lblHit >= 0 )
					walrus.selectNodeByIndex( lblHit );
				else
					walrus.handlePick( pickedId, pickPixel );
				pickPending = false;
			} else {
				walrus.updateHover( pickedId );
				if ( lblHit >= 0 ) walrus.hoveredNode = lblHit;
			}
		}

		if ( !autoThumbOutPath.empty() && vkCtx.frameNumber == autoThumbFrames ) {
			screenshotPending = true;
		}
		if ( screenshotPending && shotW > 0 ) {
			vkQueueWaitIdle( vkCtx.graphicsQueue );
			if ( !autoThumbOutPath.empty() ) {
				void* mapped = shotStage.info.pMappedData;
				bool didMap = false;
				if ( !mapped ) {
					vmaMapMemory( vkCtx.allocator, shotStage.allocation, &mapped );
					didMap = true;
				}
				const auto* src = reinterpret_cast< const uint16_t* >( mapped );
				image4u_t fullImg{ shotW, shotH };
				for ( uint32_t y = 0; y < shotH; ++y ) {
					for ( uint32_t x = 0; x < shotW; ++x ) {
						size_t base = ( size_t( y ) * shotW + x ) * 4;
						uint8_t r = uint8_t( std::clamp( glm::unpackHalf1x16( src[ base + 0 ] ), 0.0f, 1.0f ) * 255.0f + 0.5f );
						uint8_t g = uint8_t( std::clamp( glm::unpackHalf1x16( src[ base + 1 ] ), 0.0f, 1.0f ) * 255.0f + 0.5f );
						uint8_t b = uint8_t( std::clamp( glm::unpackHalf1x16( src[ base + 2 ] ), 0.0f, 1.0f ) * 255.0f + 0.5f );
						fullImg.setAt( x, y, { { r, g, b, 255 } } );
					}
				}
				if ( didMap ) vmaUnmapMemory( vkCtx.allocator, shotStage.allocation );
				fullImg.resize( 400, 225 );
				fullImg.savePNG( autoThumbOutPath );
				running = false;
			} else {
				saveDrawImagePng( shotStage, shotW, shotH );
			}
			vkCtx.destroyBuffer( shotStage );
			screenshotPending = false;
		}

		VkPresentInfoKHR presentInfo{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
		presentInfo.swapchainCount = 1;
		presentInfo.pSwapchains = &vkCtx.swapchain;
		presentInfo.pImageIndices = &imgIdx;
		VkResult pres = vkQueuePresentKHR( vkCtx.graphicsQueue, &presentInfo );
		if ( pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR ) resizePending = true;

		vkCtx.frameNumber++;
	}

	void mainLoop() {
		auto lastTime = std::chrono::high_resolution_clock::now();
		while ( running ) {
			auto now = std::chrono::high_resolution_clock::now();
			float dt = std::chrono::duration< float >( now - lastTime ).count();
			lastTime = now;
			if ( profileFramePending || oneshotMode ) {
				profileFramePending = false;
				profileFrameActive = true;
				profiler.captureOnce = true;
				cui::profiler_t::instance().reset();
			}
			int frameProfId = profileFrameActive ? cui::profiler_t::instance().begin( "Frame Total" ) : -1;
			auto frameT0 = cui::profiler_t::clock_t::now();
			processEvents();
			if ( resizePending ) handleResize();
			gui.update( dt, input, drawExtent, terminal.active );
			if ( walrus.active ) {
				walrus.springK = terminal.cvars[ "spring_walrus" ].data.x;
				walrus.damping = terminal.cvars[ "damping_walrus" ].data.x;
				walrus.nodeScale = terminal.cvars[ "nodeScale_walrus" ].data.x;
				auto getCol = [ & ]( const char* name ) -> glm::ivec3 {
					const auto& d = terminal.cvars[ name ].data;
					return { int( d.x ), int( d.y ), int( d.z ) };
				};
				walrus.theme.bg = getCol( "colBg_walrus" );
				walrus.theme.border = getCol( "colBorder_walrus" );
				walrus.theme.header = getCol( "colHeader_walrus" );
				walrus.theme.meta = getCol( "colMeta_walrus" );
				walrus.theme.text = getCol( "colText_walrus" );
				walrus.theme.lineNum = getCol( "colLineNum_walrus" );
				walrus.theme.keyword = getCol( "colKeyword_walrus" );
				walrus.theme.type = getCol( "colType_walrus" );
				walrus.theme.str = getCol( "colString_walrus" );
				walrus.theme.comment = getCol( "colComment_walrus" );
				walrus.theme.number = getCol( "colNumber_walrus" );
				walrus.theme.preproc = getCol( "colPreproc_walrus" );
				if ( !terminal.active && input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING ) {
					pickPending = true;
					pickPixel = input.getMousePos();
				}
				walrus.update( dt, input, terminal.active );
				walrus.buildPrimitives( spheres, lines, capsules );
			}
			onUpdate( dt );
			if ( !resizePending && !window.isMinimized() && window.getSize().x > 0 && window.getSize().y > 0 ) drawFrame();
			if ( frameProfId >= 0 ) {
				vkQueueWaitIdle( vkCtx.graphicsQueue );
				profiler.gatherSlot( profiler.activeSlot );
				profiler.captureOnce = false;
				size_t lastFi = ( profiler.writeIdx + gpuProfiler_t::HISTORY_LEN - 1 ) % gpuProfiler_t::HISTORY_LEN;
				for ( const auto& t : profiler.gpuFrames[ lastFi ].tasks )
					VIOLET_LOG( "  [GPU] {:<24} : {:6.2f} ms", t.name, ( t.endTime - t.startTime ) * 1000.0 );
				double ms = std::chrono::duration< double, std::milli >( cui::profiler_t::clock_t::now() - frameT0 ).count();
				cui::profiler_t::instance().end( frameProfId, ms );
				cui::profiler_t::instance().dumpTree( oneshotMode ? "Oneshot Frame Call Hierarchy" : "Frame Call Hierarchy" );
				terminal.logProfilerTree( cui::profiler_t::instance() );
				VIOLET_LOG( "Captured 1-frame profile ({:.2f} ms) - press F10 to inspect", ms );
				profileFrameActive = false;
			}
			if ( oneshotMode ) {
				running = false;
			}
		}
	}

	void shutdown() {
		vkDeviceWaitIdle( vkCtx.device );
		onShutdown();
		adam.shutdown();
		gui.shutdown();
		spheres.shutdown();
		capsules.shutdown();
		prisms.shutdown();

		lines.shutdown();
		text.shutdown();
		profiler.shutdown();
		pipelines.shutdown();

		lines.shutdown();
		textures.shutdown();
		destroyRenderTargets();
		vkCtx.destroyBuffer( pickStage );
		pickStage = {};
		bindless.shutdown( vkCtx.device );
		vkCtx.shutdown();
		window.shutdown();
		SDL_Quit();
	}
};

#endif
