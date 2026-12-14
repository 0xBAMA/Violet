#include "engine.h"
#include "gaussianSplats.h"
namespace {
struct gaussianSplatsDemo_t : public engineBase_t {
	gaussianSplatApp_t splatsApp;
	void onInit() override {
		splatsApp.init( &vkCtx, &pipelines, &gui, &text, textures, &drawImage, &pickImage, &depthImage, &adam );
		splatsApp.setOpen( true );
	}
	void onUpdate( float dt ) override {
		bool block = codeInspector.resizing || codeInspector.isMouseOnEdge( input ) || codeInspector.isMouseInside( input );
		splatsApp.update( dt, input, terminal.active, block );
	}
	void onRecord( VkCommandBuffer cmd ) override {
		VkClearColorValue bg{ { 0.055f, 0.043f, 0.094f, 1.0f } };
		vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		auto rng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &bg, 1, &rng );
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		splatsApp.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
	}
	void onShutdown() override { splatsApp.shutdown(); }
};
} // namespace
VIOLET_REGISTER_DEMO( "Gaussian Splats", "3DGS rasterizer, TinyBVH raytracer, thin-lens DoF & Adam upsampler", "gaussianSplats.png",
		      gaussianSplatsDemo_t, "projects/Demos/GaussianSplats/gaussianSplatsDemo.cpp", "projects/Demos/GaussianSplats/gaussianSplats.h",
		      "projects/Demos/GaussianSplats/shaders/splat.vert", "projects/Demos/GaussianSplats/shaders/splat.frag",
		      "projects/Demos/GaussianSplats/shaders/splatRaytrace.comp", "shaders/core/adamCopy.comp", "shaders/core/adamSweep.comp",
		      "shaders/core/adamPresent.comp" );
