#include "engine.h"
#include <stb_image.h>
namespace {
struct dvdBounceDemo_t : public engineBase_t {
	uint32_t logoTexId = bindless::INVALID_HANDLE, tintSeed = 0x12345678u;
	glm::vec2 pos{ 0.35f, 0.35f }, vel{ 0.44f, 0.34f };
	void onInit() override {
		int w = 0, h = 0, ch = 0;
		if ( stbi_uc* px = stbi_load( PROJECT_ROOT_DIR "/projects/Demos/DvdBounce/dvd-logo-png-transparent.png", &w, &h, &ch, 4 ) ) {
			image4u_t img{ uint32_t( w ), uint32_t( h ), px };
			stbi_image_free( px );
			logoTexId = textures.uploadRGBA8( "dvdLogoDemo", img );
		}
		rasterConfig_t cfg{};
		cfg.name	    = "DvdLogoDemo";
		cfg.shaderPathVert  = PROJECT_ROOT_DIR "/projects/Demos/DvdBounce/shaders/dvdLogo.vert";
		cfg.shaderPathFrag  = PROJECT_ROOT_DIR "/projects/Demos/DvdBounce/shaders/dvdLogo.frag";
		cfg.drawImage	    = &drawImage;
		cfg.depthImage	    = &depthImage;
		cfg.clearColor	    = true;
		cfg.clearColorValue = { 1.0f, 1.0f, 1.0f, 1.0f };
		cfg.blendMode	    = blendMode_t::ALPHA;
		cfg.depthTest = cfg.depthWrite = false;
		cfg.dispatch		       = []( VkCommandBuffer c ) { vkCmdDraw( c, 6, 1, 0, 0 ); };
		pipelines.add( cfg );
	}
	void onUpdate( float dt ) override {
		pos += vel * dt;
		bool bounce = false;
		if ( pos.x < 0.18f ) {
			pos.x  = 0.18f;
			vel.x  = -vel.x;
			bounce = true;
		} else if ( pos.x > 0.82f ) {
			pos.x  = 0.82f;
			vel.x  = -vel.x;
			bounce = true;
		}
		if ( pos.y < 0.11f ) {
			pos.y  = 0.11f;
			vel.y  = -vel.y;
			bounce = true;
		} else if ( pos.y > 0.89f ) {
			pos.y  = 0.89f;
			vel.y  = -vel.y;
			bounce = true;
		}
		if ( bounce ) tintSeed = genSeed();
	}
	void onRecord( VkCommandBuffer cmd ) override {
		if ( auto* pipe = pipelines.get( "DvdLogoDemo" ) ) {
			pipe->pushConstants.param0 = logoTexId;
			pipe->pushConstants.param1 = ( uint32_t( pos.y * 65535.0f ) << 16u ) | uint32_t( pos.x * 65535.0f );
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, tintSeed, uint32_t( vkCtx.frameNumber ) );
		}
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
};
} // namespace
VIOLET_REGISTER_DEMO( "Bouncing DVD", "Bindless texture sampling with edge-bounce tinting", "dvdBounce.png", dvdBounceDemo_t,
		      "projects/Demos/DvdBounce/dvdBounceDemo.cpp", "projects/Demos/DvdBounce/shaders/dvdLogo.vert",
		      "projects/Demos/DvdBounce/shaders/dvdLogo.frag" );
