// =============================================================================
// lensUtil.cpp - LensUtil Application Implementation
// =============================================================================
#include "engine.h"
#include "radialMenu.h"
#include <array>

namespace {

struct lensUtilApp_t : public engineBase_t {
	static constexpr std::array< radialMenuItem_t, 3 > ITEMS = { {
		{ "INTERFACE ALPHA", { 0.42f, 0.09f, 0.14f } },
		{ "INTERFACE BETA", { 0.08f, 0.36f, 0.24f } },
		{ "INTERFACE GAMMA", { 0.10f, 0.22f, 0.46f } }
	} };

	radialMenu_t menu;

	void onInit() override { 
		menu.init( pipelines, text, &drawImage, &pickImage, ITEMS );
	}

	void onUpdate( float dt ) override {
		menu.update( dt, input, getPickedId().x, terminal.active );
	}

	void onRecord( VkCommandBuffer cmd ) override {
		menu.drawText( text, drawExtent, terminal.active );

		if ( !menu.active ) {
			const glm::vec3 c = ITEMS[ menu.selectedIdx ].clearColor;
			VkClearColorValue clr{ { c.r, c.g, c.b, 1.0f } };
			VkImageSubresourceRange rng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
			vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_GENERAL, &clr, 1, &rng );
			return;
		}

		menu.render( cmd, pipelines, vkCtx.device, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
		samplePick( cmd, input.getMousePos() );
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
};

} // namespace

VIOLET_REGISTER_PROJECT( "LensUtil", "Lens Utilities (data processing and preview)", "assets/folderIcon.png", lensUtilApp_t,
			 "projects/LensUtil/lensUtil.cpp", "projects/LensUtil/radialMenu.h", "projects/LensUtil/shaders/menu.vert",
			 "projects/LensUtil/shaders/menu.frag" );
