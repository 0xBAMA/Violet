// =============================================================================
// radialMenu.h - Xbox-Style Radial Orbital Menu Subsystem
//   - Registers the fullscreen radial menu pass and text overlay layer
//   - Handles keyboard, scroll wheel, and GPU-picked mouse navigation
//   - Exposes active state and selected index for top-level view switching
// =============================================================================
#ifndef RADIALMENU_H
#define RADIALMENU_H

#include "inputHandler.h"
#include "textRenderer.h"
#include "vk/pipelineManager.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>

struct radialMenuItem_t {
	const char* label;
	glm::vec3 clearColor;
};

struct alignas( 16 ) radialMenuUbo_t {
	glm::uvec4 menuMeta{ bindless::INVALID_HANDLE, 0u, 0u, 0u };
	glm::uvec4 itemLabels[ 8 ][ 4 ]{};
};

struct radialMenu_t {
	bool active = true;
	int selectedIdx = 0;
	int hoveredIdx = -1;
	float visualScroll = 0.0f;
	std::span< const radialMenuItem_t > items;
	vulkanContext_t* vkCtx = nullptr;
	allocatedBuffer_t ubo{};
	uint32_t fontTexId = bindless::INVALID_HANDLE;

	void init( vulkanContext_t& ctx, pipelineManager_t& pipelines, textRenderer_t& text, allocatedImage_t* drawImg, allocatedImage_t* pickImg, std::span< const radialMenuItem_t > menuItems ) {
		vkCtx = &ctx;
		items = menuItems;
		text.registerFont( "lensFont", PROJECT_ROOT_DIR "/assets/codepage437.png" );
		fontTexId = text.fonts.count( "lensFont" ) ? text.fonts[ "lensFont" ].sampledIndex : bindless::INVALID_HANDLE;
		ubo = vkCtx->createBuffer( sizeof( radialMenuUbo_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "LensMenuUBO" );

		radialMenuUbo_t data{};
		const uint32_t cnt = std::min< uint32_t >( uint32_t( items.size() ), 8u );
		data.menuMeta = { fontTexId, cnt, 0u, 0u };
		for ( uint32_t i = 0; i < cnt; ++i ) {
			const char* s = items[ i ].label ? items[ i ].label : "";
			for ( uint32_t c = 0; c < 16u && s[ c ] != '\0'; ++c ) {
				data.itemLabels[ i ][ c >> 2u ][ c & 3u ] = uint8_t( s[ c ] );
			}
		}
		if ( ubo.info.pMappedData ) std::memcpy( ubo.info.pMappedData, &data, sizeof( data ) );

		rasterConfig_t cfg{};
		cfg.name = "LensMenu";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/fullscreen.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/menu.frag";
		cfg.drawImage = drawImg;
		cfg.pickImage = pickImg;
		cfg.clearPick = true;
		cfg.depthTest = cfg.depthWrite = false;
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( radialMenuUbo_t ), 0, [ this ]() { return resource_t( ubo.buffer ); } } };
		cfg.dispatch = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
		pipelines.add( cfg );
	}
	void stepSelection( int delta ) {
		const int count = int( items.size() );
		if ( count > 0 ) selectedIdx = std::clamp( selectedIdx + delta, 0, count - 1 );
	}

	void update( float dt, const inputHandler_t& input, uint32_t pickedId, bool consoleOpen ) {
		if ( consoleOpen ) return;
		if ( !active ) {
			if ( input.getState4( KEY_ESCAPE ) == KEYSTATE_RISING && !input.shiftHeld() ) active = true;
			return;
		}
		if ( input.getState4( KEY_UP ) == KEYSTATE_RISING || input.getMouseWheel().y < -0.1f ) stepSelection( -1 );
		if ( input.getState4( KEY_DOWN ) == KEYSTATE_RISING || input.getMouseWheel().y > 0.1f ) stepSelection( 1 );
		hoveredIdx = ( pickedId >= 1u && pickedId <= uint32_t( items.size() ) ) ? int( pickedId - 1u ) : -1;
		const bool clicked = input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING && hoveredIdx >= 0;
		const bool confirmed = input.getState4( KEY_ENTER ) == KEYSTATE_RISING;
		if ( clicked ) {
			if ( hoveredIdx == selectedIdx )
				active = false;
			else
				selectedIdx = hoveredIdx;
		} else if ( confirmed )
			active = false;
		visualScroll = glm::mix( visualScroll, float( selectedIdx ), 1.0f - std::exp( -14.0f * std::min( dt, 0.05f ) ) );
	}

	void render( VkCommandBuffer cmd, pipelineManager_t& pipelines, VkDevice device, descriptorAllocator_t& alloc, VkExtent2D extent, uint32_t seed, uint32_t frame ) const {
		if ( auto* pipe = pipelines.get( "LensMenu" ) ) {
			pipe->pushConstants.param0 = ( extent.width & 0xFFFFu ) | ( ( extent.height & 0xFFFFu ) << 16u );
			std::memcpy( &pipe->pushConstants.param1, &visualScroll, sizeof( float ) );
			pipe->invoke( cmd, device, alloc, seed, frame );
		}
	}

	void shutdown() {
		if ( vkCtx && ubo.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( ubo );
			ubo = {};
		}
	}
};
#endif