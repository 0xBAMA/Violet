// =============================================================================
// lensUtil.cpp - LensUtil Application Implementation
// =============================================================================
#include "browserMode.h"
#include "draftingMode.h"
#include "engine.h"
#include "lens.h"
#include "radialMenu.h"
#include <array>

namespace {

struct lensUtilApp_t : public engineBase_t {
	static constexpr std::array< radialMenuItem_t, 3 > ITEMS = { {
	    { "LENS DRAFTING", { 0.05f, 0.06f, 0.09f } },
	    { "LENS BROWSER", { 0.08f, 0.24f, 0.36f } },
	    { "INTERFACE GAMMA", { 0.10f, 0.22f, 0.46f } },
	} };

	lens_t activeLens;
	radialMenu_t menu;
	draftingMode_t drafting;
	browserMode_t browser;

	void onInit() override {
		menu.init( pipelines, text, &drawImage, &pickImage, ITEMS );
		drafting.init( vkCtx, pipelines, textures, gui, activeLens );
		browser.init( vkCtx, bindless, pipelines, gui );
	}

	void onUpdate( float dt ) override {
		const bool wasInMenu = menu.active;
		menu.update( dt, input, getPickedId().x, wantCaptureKeyboard() );

		if ( wasInMenu && !menu.active ) {
			drafting.setActive( menu.selectedIdx == 0 );
			browser.setActive( menu.selectedIdx == 1 );
		} else if ( !wasInMenu && menu.active ) {
			drafting.setActive( false );
			browser.setActive( false );
		}

		if ( drafting.active ) drafting.update( input, drawExtent, wantCaptureKeyboard(), wantCaptureMouse() );
		if ( browser.active ) browser.update( input, wantCaptureKeyboard() );
	}

	void onRecord( VkCommandBuffer cmd ) override {
		menu.drawText( text, drawExtent, wantCaptureKeyboard() );

		if ( !menu.active ) {
			if ( menu.selectedIdx == 0 ) {
				drafting.renderBackground( cmd, pipelines, vkCtx.device, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
				return;
			}
			if ( menu.selectedIdx == 1 ) {
				browser.render( cmd, pipelines, vkCtx.device, vkCtx.currentFrame().descriptors, drawImage.image, genSeed(), uint32_t( vkCtx.frameNumber ) );
				return;
			}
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

	void onShutdown() override {
		drafting.shutdown();
		browser.shutdown();
	}
};

} // namespace

VIOLET_REGISTER_PROJECT( "LensUtil", "Lens Utilities (data processing and preview)", "assets/folderIcon.png", lensUtilApp_t, "projects/LensUtil/lensUtil.cpp", "projects/LensUtil/browserMode.h", "projects/LensUtil/draftingMode.h", "projects/LensUtil/lens.h", "projects/LensUtil/lensUiHelpers.h", "projects/LensUtil/radialMenu.h", "projects/LensUtil/shaders/fullscreen.vert", "projects/LensUtil/shaders/menu.frag", "projects/LensUtil/shaders/refPreview.frag", "projects/LensUtil/shaders/lensCrossSection.frag" );

