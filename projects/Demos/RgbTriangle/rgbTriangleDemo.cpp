#include "engine.h"
namespace {
struct rgbTriangleDemo_t : public engineBase_t {
	void onInit() override {
		rasterConfig_t cfg{};
		cfg.name	    = "RgbTriangle";
		cfg.shaderPathVert  = PROJECT_ROOT_DIR "/projects/Demos/RgbTriangle/shaders/rasterDemo.vert";
		cfg.shaderPathFrag  = PROJECT_ROOT_DIR "/projects/Demos/RgbTriangle/shaders/rasterDemo.frag";
		cfg.drawImage	    = &drawImage;
		cfg.depthImage	    = &depthImage;
		cfg.clearColor	    = true;
		cfg.clearColorValue = { 0.032f, 0.024f, 0.056f, 1.0f };
		cfg.depthTest = cfg.depthWrite = false;
		cfg.dispatch		       = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
		pipelines.add( cfg );
	}
	void onRecord( VkCommandBuffer cmd ) override {
		if ( auto* pipe = pipelines.get( "RgbTriangle" ) )
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
};
} // namespace
VIOLET_REGISTER_DEMO( "RGB Triangle", "Dynamic-rendering rotating vertex-colored triangle", "rgbTriangle.png", rgbTriangleDemo_t,
		      "projects/Demos/RgbTriangle/rgbTriangleDemo.cpp", "projects/Demos/RgbTriangle/shaders/rasterDemo.vert",
		      "projects/Demos/RgbTriangle/shaders/rasterDemo.frag" );
