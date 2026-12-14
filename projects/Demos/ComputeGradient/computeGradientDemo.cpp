#include "engine.h"
namespace {
struct computeGradientDemo_t : public engineBase_t {
	void onInit() override {
		computeConfig_t cfg{};
		cfg.name	= "ComputeGradient";
		cfg.shaderPath	= PROJECT_ROOT_DIR "/projects/Demos/ComputeGradient/shaders/hello.comp";
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ & ]() { return ( resource_t( &drawImage ) ); } } };
		pipelines.add( cfg );
	}
	void onRecord( VkCommandBuffer cmd ) override {
		if ( auto* pipe = pipelines.get( "ComputeGradient" ) ) {
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
			pipe->pushConstants.param0 = 0u;
			pipe->pushConstants.param1 = ( drawExtent.width & 0xFFFFu ) | ( ( drawExtent.height & 0xFFFFu ) << 16u );
			pipe->computeCfg.dispatch  = [ ext = drawExtent ]( VkCommandBuffer c ) {
				 vkCmdDispatch( c, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1u );
			};
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		}
	}
};
} // namespace
VIOLET_REGISTER_DEMO( "Compute Gradient", "Fullscreen animated cosine palette compute shader", "computeGradient.png", computeGradientDemo_t,
		      "projects/Demos/ComputeGradient/computeGradientDemo.cpp", "projects/Demos/ComputeGradient/shaders/hello.comp" );
