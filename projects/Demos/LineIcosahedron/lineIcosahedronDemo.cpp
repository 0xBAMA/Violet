#include "engine.h"
namespace {
struct lineIcosahedronDemo_t : public engineBase_t {
	void onInit() override {
		thumbCaptureW = 400;
		thumbCaptureH = 225;
		rasterConfig_t cfg{};
		cfg.name	    = "LineIcosahedron";
		cfg.shaderPathVert  = PROJECT_ROOT_DIR "/projects/Demos/LineIcosahedron/shaders/icosahedron.vert";
		cfg.shaderPathFrag  = PROJECT_ROOT_DIR "/projects/Demos/LineIcosahedron/shaders/icosahedron.frag";
		cfg.drawImage	    = &drawImage;
		cfg.depthImage	    = &depthImage;
		cfg.topology	    = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
		cfg.clearColor	    = true;
		cfg.clearColorValue = { 0.032f, 0.024f, 0.056f, 1.0f };
		cfg.depthTest = cfg.depthWrite = false;
		cfg.dispatch		       = []( VkCommandBuffer c ) { vkCmdDraw( c, 60, 1, 0, 0 ); };
		pipelines.add( cfg );
	}
	void onRecord( VkCommandBuffer cmd ) override {
		if ( auto* pipe = pipelines.get( "LineIcosahedron" ) ) {
			pipe->pushConstants.param0 = drawExtent.width;
			pipe->pushConstants.param1 = drawExtent.height;
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		}
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
};
} // namespace
VIOLET_REGISTER_DEMO( "Line Icosahedron", "3D wireframe golden-ratio icosahedron", "lineIcosahedron.png", lineIcosahedronDemo_t,
		      "projects/Demos/LineIcosahedron/lineIcosahedronDemo.cpp", "projects/Demos/LineIcosahedron/shaders/icosahedron.vert",
		      "projects/Demos/LineIcosahedron/shaders/icosahedron.frag" );
