// =============================================================================
// Horatio
//   experimental vehicle game named for Horatio Nelson Jackson
// =============================================================================
#include "engine.h"
namespace {
struct horatioApp_t : public engineBase_t {

	void onInit() override {
		// init code
	}

	void onUpdate( float dt ) override {
		// update code
	}

	void onRecord( VkCommandBuffer cmd ) override {
		// command buffer recording - primarily for rendering
		VkClearColorValue clearBlack  = { { 0.032f, 0.024f, 0.056f, 1.0f } };
		VkImageSubresourceRange range = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_GENERAL, &clearBlack, 1, &range );
	}

	void onShutdown() override {
		// anything that needs to happen on program shutdown
	}
};
} // namespace

VIOLET_REGISTER_PROJECT( "Horatio", "Horatio description", "assets/folderIcon.png", horatioApp_t, "projects/Horatio/horatio.cpp" );
