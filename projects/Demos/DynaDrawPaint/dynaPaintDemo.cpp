#include "dynaPaint.h"
#include "engine.h"
namespace {
struct dynaPaintDemo_t : public engineBase_t {
	dynaPaintApp_t paintApp;
	void onInit() override {
		paintApp.init( &vkCtx, &pipelines, &gui, &text, textures );
		paintApp.setOpen( true );
		gui.postRender = [ this ]( VkCommandBuffer cmd, frameData_t& fd ) {
			if ( paintApp.open && !terminal.active )
				paintApp.recordCanvasPasses( cmd, fd.descriptors, drawImage, genSeed(), uint32_t( vkCtx.frameNumber ) );
		};
	}
	void onUpdate( float dt ) override {
		paintApp.updateAndLayout( dt, input, terminal.active, false, drawExtent );
		paintApp.handleSaveIfPending();
	}
	void onRecord( VkCommandBuffer cmd ) override {
		VkClearColorValue bg{ { 0.032f, 0.024f, 0.056f, 1.0f } };
		vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		auto rng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &bg, 1, &rng );
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
	void onShutdown() override { paintApp.shutdown(); }
};
} // namespace
VIOLET_REGISTER_DEMO( "DynaDraw Paint", "Calligraphic velocity-sensitive ribbon & bristle canvas", "dynaDraw.png", dynaPaintDemo_t,
		      "projects/Demos/DynaDrawPaint/dynaPaintDemo.cpp", "projects/Demos/DynaDrawPaint/dynaPaint.h",
		      "projects/Demos/DynaDrawPaint/shaders/paintStroke.comp" );
