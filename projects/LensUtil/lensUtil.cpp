// =============================================================================
// lensUtil.cpp - LensUtil Radial Menu
// =============================================================================
#include "engine.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

struct lensUtilApp_t : public engineBase_t {
	bool inMenu	   = true;
	int selectedIdx	   = 0;
	float visualScroll = 0.0f;

	const char* labels[ 3 ]	    = { "INTERFACE ALPHA", "INTERFACE BETA", "INTERFACE GAMMA" };
	const glm::vec3 colors[ 3 ] = { { 0.42f, 0.09f, 0.14f }, { 0.08f, 0.36f, 0.24f }, { 0.10f, 0.22f, 0.46f } };

	void onInit() override {
		text.registerFont( "lensFont", PROJECT_ROOT_DIR "/assets/codepage437.png" );
		text.addLayer( "lensMenu", "lensFont", { 0, 0 }, 10 );

		rasterConfig_t cfg{};
		cfg.name	   = "LensMenu";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/menu.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/menu.frag";
		cfg.drawImage	   = &drawImage;
		cfg.depthTest	   = false;
		cfg.depthWrite	   = false;
		cfg.dispatch	   = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
		pipelines.add( cfg );
	}

	void step( int d ) { selectedIdx = ( selectedIdx + d + 3 ) % 3; }

	int hitOption( ivec2 mouse ) const {
		float w = float( std::max( 1u, drawExtent.width ) ), h = float( std::max( 1u, drawExtent.height ) );
		vec2 uv = vec2( ( mouse.x / w * 2.0f - 1.0f ) * ( w / h ), mouse.y / h * 2.0f - 1.0f );
		for ( int i = 0; i < 3; ++i ) {
			float a	 = -( float( i ) - visualScroll ) * 0.38f;
			vec2 pod = vec2( -0.52f, 0.0f ) + vec2( std::cos( a ), std::sin( a ) ) * 0.46f;
			if ( uv.x >= pod.x - 0.05f && uv.x <= pod.x + 0.76f && std::abs( uv.y - pod.y ) <= 0.055f ) return i;
		}
		return -1;
	}

	void onUpdate( float dt ) override {
		if ( terminal.active ) return;
		if ( !inMenu ) {
			if ( input.getState4( KEY_ESCAPE ) == KEYSTATE_RISING && !input.shiftHeld() ) inMenu = true;
			return;
		}
		if ( input.getState4( KEY_UP ) == KEYSTATE_RISING || input.getMouseWheel().y > 0.1f ) step( -1 );
		if ( input.getState4( KEY_DOWN ) == KEYSTATE_RISING || input.getMouseWheel().y < -0.1f ) step( 1 );

		int hov = hitOption( input.getMousePos() );
		if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING && hov >= 0 ) {
			if ( hov == selectedIdx )
				inMenu = false;
			else
				selectedIdx = hov;
		}
		if ( input.getState4( KEY_ENTER ) == KEYSTATE_RISING ) inMenu = false;

		visualScroll = glm::mix( visualScroll, float( selectedIdx ), 1.0f - std::exp( -14.0f * std::min( dt, 0.05f ) ) );
	}

	void onRecord( VkCommandBuffer cmd ) override {
		auto* lyr = text.getLayer( "lensMenu" );
		if ( lyr ) {
			lyr->clear();
			lyr->visible = inMenu && !terminal.active;
		}

		if ( !inMenu ) {
			glm::vec3 c = colors[ selectedIdx ];
			VkClearColorValue clr{ { c.r, c.g, c.b, 1.0f } };
			VkImageSubresourceRange rng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
			vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_GENERAL, &clr, 1, &rng );
			return;
		}

		if ( auto* pipe = pipelines.get( "LensMenu" ) ) {
			pipe->pushConstants.param0 = ( drawExtent.width & 0xFFFFu ) | ( ( drawExtent.height & 0xFFFFu ) << 16u );
			std::memcpy( &pipe->pushConstants.param1, &visualScroll, sizeof( float ) );
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		}

		if ( lyr && lyr->visible ) {
			float ar = float( drawExtent.width ) / float( std::max( 1u, drawExtent.height ) );
			lyr->writeString( { 3, 2 }, "LENSUTIL // SELECT INTERFACE", { 195, 205, 235 } );
			for ( int i = 0; i < 3; ++i ) {
				float a	     = -( float( i ) - visualScroll ) * 0.38f;
				vec2 pos     = vec2( -0.52f, 0.0f ) + vec2( std::cos( a ), std::sin( a ) ) * 0.46f + vec2( 0.11f, 0.0f );
				uint32_t col = uint32_t( std::clamp( ( pos.x / ar * 0.5f + 0.5f ) * lyr->cols, 0.0f, float( lyr->cols - 1 ) ) );
				uint32_t row = uint32_t( std::clamp( ( pos.y * 0.5f + 0.5f ) * lyr->rows, 0.0f, float( lyr->rows - 1 ) ) );
				lyr->writeString( { col, row }, labels[ i ],
						  i == selectedIdx ? glm::ivec3{ 255, 255, 255 } : glm::ivec3{ 165, 175, 205 } );
			}
			lyr->writeString( { 3, lyr->rows - 2 }, "[Up/Down/Wheel] Navigate   [Enter/Click] Open   [Esc] Back", { 130, 140, 170 } );
		}
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
};

} // namespace

VIOLET_REGISTER_PROJECT( "LensUtil", "Lens Utilities (data processing and preview)", "assets/folderIcon.png", lensUtilApp_t, "projects/LensUtil/lensUtil.cpp",
			 "projects/LensUtil/shaders/menu.vert", "projects/LensUtil/shaders/menu.frag" );
