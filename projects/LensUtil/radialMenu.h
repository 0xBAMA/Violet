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

struct radialMenu_t {
	bool active	   = true;
	int selectedIdx	   = 0;
	int hoveredIdx	   = -1;
	float visualScroll = 0.0f;
	std::span< const radialMenuItem_t > items;

	void init( pipelineManager_t& pipelines, textRenderer_t& text, allocatedImage_t* drawImg, allocatedImage_t* pickImg,
		   std::span< const radialMenuItem_t > menuItems ) {
		items = menuItems;
		text.registerFont( "lensFont", PROJECT_ROOT_DIR "/assets/codepage437.png" );
		text.addLayer( "lensMenu", "lensFont", { 0, 0 }, 10 );

		rasterConfig_t cfg{};
		cfg.name	   = "LensMenu";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/menu.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/menu.frag";
		cfg.drawImage	   = drawImg;
		cfg.pickImage	   = pickImg;
		cfg.clearPick	   = true;
		cfg.depthTest	   = false;
		cfg.depthWrite	   = false;
		cfg.dispatch	   = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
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

		const bool clicked   = input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING && hoveredIdx >= 0;
		const bool confirmed = input.getState4( KEY_ENTER ) == KEYSTATE_RISING;
		if ( clicked ) {
			if ( hoveredIdx == selectedIdx )
				active = false;
			else
				selectedIdx = hoveredIdx;
		} else if ( confirmed ) {
			active = false;
		}

		visualScroll = glm::mix( visualScroll, float( selectedIdx ), 1.0f - std::exp( -14.0f * std::min( dt, 0.05f ) ) );
	}

	void drawText( textRenderer_t& text, VkExtent2D extent, bool consoleOpen ) const {
		auto* lyr = text.getLayer( "lensMenu" );
		if ( !lyr ) return;
		lyr->clear();
		lyr->visible = active && !consoleOpen;
		if ( !lyr->visible ) return;

		const float aspect = float( extent.width ) / float( std::max( 1u, extent.height ) );
		lyr->writeString( { 3, 2 }, "LENSUTIL // SELECT INTERFACE", { 195, 205, 235 } );

		for ( int i = 0; i < int( items.size() ); ++i ) {
			const float angle = -( float( i ) - visualScroll ) * 0.38f;
			const vec2 anchor = vec2( -0.52f, 0.0f ) + vec2( std::cos( angle ), std::sin( angle ) ) * 0.46f + vec2( 0.11f, -0.01f );
			const float u	  = std::clamp( ( anchor.x / aspect ) * 0.5f + 0.5f, 0.0f, 0.999f );
			const float v	  = std::clamp( anchor.y * 0.5f + 0.5f, 0.0f, 0.999f );
			const glm::uvec2 cell{ uint32_t( u * float( lyr->cols ) ), uint32_t( v * float( lyr->rows ) ) };
			const glm::ivec3 col = ( i == selectedIdx ) ? glm::ivec3{ 255, 255, 255 }
								    : ( i == hoveredIdx ? glm::ivec3{ 215, 225, 245 } : glm::ivec3{ 165, 175, 205 } );
			lyr->writeString( cell, items[ i ].label, col );
		}

		lyr->writeString( { 3, lyr->rows - 2 }, "[Up/Down/Wheel] Navigate   [Enter/Click] Open   [Esc] Back", { 130, 140, 170 } );
	}

	void render( VkCommandBuffer cmd, pipelineManager_t& pipelines, VkDevice device, descriptorAllocator_t& alloc, VkExtent2D extent,
		     uint32_t seed, uint32_t frame ) const {
		if ( auto* pipe = pipelines.get( "LensMenu" ) ) {
			pipe->pushConstants.param0 = ( extent.width & 0xFFFFu ) | ( ( extent.height & 0xFFFFu ) << 16u );
			std::memcpy( &pipe->pushConstants.param1, &visualScroll, sizeof( float ) );
			pipe->invoke( cmd, device, alloc, seed, frame );
		}
	}
};

#endif
