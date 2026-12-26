// =============================================================================
// lensUtil.cpp - LensUtil Application Implementation
// =============================================================================
#include "browserMode.h"
#include "draftingMode.h"
#include "engine.h"
#include "lens.h"
#include "radialMenu.h"
#include "simulatorMode.h"
#include "viewer3dMode.h"
#include <array>

namespace {

struct lensUtilApp_t : public engineBase_t {
	static constexpr std::array< radialMenuItem_t, 5 > ITEMS = { {
	    { "LENS DRAFTING", { 0.05f, 0.06f, 0.09f } },
	    { "LENS BROWSER", { 0.08f, 0.24f, 0.36f } },
	    { "2D SIMULATOR", { 0.10f, 0.22f, 0.46f } },
	    { "SHOWROOM", { 0.06f, 0.22f, 0.26f } },
	    { "3D SIMULATOR", { 0.28f, 0.16f, 0.42f } },
	} };

	lens_t activeLens;
	radialMenu_t menu;
	draftingMode_t drafting;
	browserMode_t browser;
	simulatorMode_t simulator;
	viewer3dMode_t viewer3d;
	glassLegend_t glassLegend;
	lensRowEditor_t rowEditor;

	void onInit() override {
		menu.init( vkCtx, pipelines, text, &drawImage, &pickImage, ITEMS );
		drafting.init( vkCtx, pipelines, textures, gui, activeLens );
		rowEditor.init( gui, activeLens, [ this ]() { browser.renderDirty = true; } );
		drafting.rowEditor = &rowEditor;
		browser.init( vkCtx, bindless, pipelines, gui, activeLens, rowEditor );
		simulator.init( vkCtx, pipelines, gui, activeLens );
		viewer3d.init( vkCtx, textures, pipelines, gui, &drawImage, &depthImage, activeLens );
		simulator.cp437TexId = menu.items.empty() ? bindless::INVALID_HANDLE : text.fonts[ "lensFont" ].sampledIndex;
		glassLegend.init( vkCtx, bindless, pipelines, gui );
		gui.bindButton( "lensEntryWin", "btnGlassLegend", [ this ]() { glassLegend.toggle( gui ); } );
		gui.bindButton( "lensBrowserListWin", "btnGlassLegend", [ this ]() { glassLegend.toggle( gui ); } );
	}

	void onUpdate( float dt ) override {
		if ( glassLegend.isVisible( gui ) && !wantCaptureKeyboard() && input.getState4( KEY_ESCAPE ) == KEYSTATE_RISING && !input.shiftHeld() ) {
			glassLegend.setVisible( gui, false );
			return;
		}
		glassLegend.update( gui, input );
		const bool wasInMenu = menu.active;
		menu.update( dt, input, getPickedId(), wantCaptureKeyboard() );

		if ( wasInMenu && !menu.active ) {
			drafting.setActive( menu.selectedIdx == 0 );
			browser.setActive( menu.selectedIdx == 1 );
			simulator.setActive( menu.selectedIdx == 2 );
			viewer3d.setActive( menu.selectedIdx >= 3, menu.selectedIdx == 4 );
		} else if ( !wasInMenu && menu.active ) {
			drafting.setActive( false );
			glassLegend.setVisible( gui, false );
			browser.setActive( false );
			simulator.setActive( false );
			viewer3d.setActive( false, false );
		}

		if ( drafting.active ) drafting.update( input, drawExtent, wantCaptureKeyboard(), wantCaptureMouse() );
		if ( browser.active ) browser.update( input, wantCaptureKeyboard() );
		if ( simulator.active ) simulator.update( input, wantCaptureKeyboard(), wantCaptureMouse() );
		if ( viewer3d.active ) viewer3d.update( input, drawExtent, wantCaptureKeyboard(), wantCaptureMouse() );
		if ( browser.active && glassLegend.isVisible( gui ) && browser.hoveredGlassIface >= 0 && browser.hoveredGlassIface < int( activeLens.interfaces.size() ) && !activeLens.interfaces[ browser.hoveredGlassIface ].isAir ) {
			const auto& itf = activeLens.interfaces[ browser.hoveredGlassIface ];
			glassLegend.setExternalGlassHover( true, itf.abbeNumber, itf.index, itf.glassType );
		} else {
			glassLegend.setExternalGlassHover( false );
		}
	}

	void onRecord( VkCommandBuffer cmd ) override {
		if ( !menu.active && glassLegend.isVisible( gui ) ) glassLegend.renderGpu( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );

		if ( !menu.active ) {
			if ( menu.selectedIdx == 0 ) {
				drafting.renderBackground( cmd, pipelines, vkCtx.device, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
				return;
			}
			if ( menu.selectedIdx == 1 ) {
				browser.render( cmd, pipelines, vkCtx.device, vkCtx.currentFrame().descriptors, drawImage.image, genSeed(), uint32_t( vkCtx.frameNumber ) );
				return;
			}
			if ( menu.selectedIdx == 2 ) {
				simulator.render( cmd, pipelines, vkCtx.device, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
				return;
			}
			viewer3d.render( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
			return;
		}

		menu.render( cmd, pipelines, vkCtx.device, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
		if ( pickStage.buffer != VK_NULL_HANDLE && drawExtent.width > 0 && drawExtent.height > 0 ) {
			vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			ivec2 mp = input.getMousePos();
			VkBufferImageCopy reg{ 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { std::clamp( mp.x, 0, int( drawExtent.width ) - 1 ), std::clamp( mp.y, 0, int( drawExtent.height ) - 1 ), 0 }, { 1, 1, 1 } };
			vkCmdCopyImageToBuffer( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pickStage.buffer, 1, &reg );
			vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
		}
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}

	void onShutdown() override {
		drafting.shutdown();
		browser.shutdown();
		simulator.shutdown();
		viewer3d.shutdown();
		glassLegend.shutdown();
		menu.shutdown();
	}
};

} // namespace

VIOLET_REGISTER_PROJECT( "LensUtil", "Lens Utilities (data processing and preview)", "assets/folderIcon.png", lensUtilApp_t, "projects/LensUtil/lensUtil.cpp", "projects/LensUtil/browserMode.h", "projects/LensUtil/draftingMode.h", "projects/LensUtil/lens.h", "projects/LensUtil/lensUiHelpers.h", "projects/LensUtil/radialMenu.h", "projects/LensUtil/shaders/fullscreen.vert", "projects/LensUtil/shaders/menu.frag", "projects/LensUtil/shaders/refPreview.frag", "projects/LensUtil/shaders/lensCrossSection.frag", "projects/LensUtil/shaders/glassLegend.frag", "projects/LensUtil/viewer3dMode.h", "projects/LensUtil/shaders/lens3d.comp", "projects/LensUtil/shaders/pupilLut.comp", "shaders/include/wood.glsl" );
