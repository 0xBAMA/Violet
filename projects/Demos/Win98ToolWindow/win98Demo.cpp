#include "engine.h"

namespace {

struct win98Demo_t : public engineBase_t {
	void onInit() override {
		showGuiInThumb = true;
		win98Window_t toolsWin{};
		toolsWin.id	  = "demoTools";
		toolsWin.title	  = "Violet // Win98 Control Showcase";
		toolsWin.x	  = 24;
		toolsWin.y	  = 24;
		toolsWin.w	  = 360;
		toolsWin.tabs	  = { "Widgets", "Sliders", "Display", "Audio", "About" };
		toolsWin.elements = {
		    { "navBack", "Back", "", win98ElemType_e::NAV_BUTTON, 0, 1 },
		    { "navFwd", "Forward", "", win98ElemType_e::NAV_BUTTON, 0, 2 },
		    { "navUp", "Up", "", win98ElemType_e::NAV_BUTTON, 0, 3 },
		    { "navHome", "Home", "", win98ElemType_e::NAV_BUTTON, 0, 4 },
		    { "btnToast", "Trigger Toast Notification", "", win98ElemType_e::BUTTON, 0 },
		    { "chkFeature", "Enable Feature Flag", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, true },
		    { "radAlpha", "Radio Choice: Alpha", "demoRad", win98ElemType_e::RADIO, 0, 0, 0, 0, 1, 1 },
		    { "radBeta", "Radio Choice: Beta", "demoRad", win98ElemType_e::RADIO, 0, 0, 0, 0, 1, 0 },
		    { "sep1", "", "", win98ElemType_e::SEPARATOR, 0 },
		    { "txtInput", "Text Input", "", win98ElemType_e::TEXT_INPUT, 0, 0, 0, 0, 1, 0, 0, 10, false, false, "Violet 1.3" },
		    { "drpMode",
		      "Dropdown Selector",
		      "",
		      win98ElemType_e::DROPDOWN,
		      0,
		      0,
		      0,
		      0,
		      1,
		      0,
		      0,
		      10,
		      false,
		      false,
		      "",
		      { "Standard Mode", "High Precision", "Debug Wireframe" } },

		    { "sldFloat", "Float Parameter", "", win98ElemType_e::SLIDER_FLOAT, 1, 0, 0.65f, 0.0f, 1.0f },
		    { "sldInt", "Integer Steps", "", win98ElemType_e::SLIDER_INT, 1, 0, 16.0f, 1.0f, 64.0f, 16 },
		    { "lblProg", "Animated Progress Bar:", "", win98ElemType_e::LABEL, 1 },
		    { "prgBar", "Progress", "", win98ElemType_e::PROGRESS, 1, 0, 0.5f, 0.0f, 1.0f },

		    { "lblDisp", "2-Channel R32G32_UINT GPU Picking & Gradients", "", win98ElemType_e::LABEL, 2 },

		    { "sldVol", "Master Gain", "", win98ElemType_e::SLIDER_FLOAT, 3, 0, 0.80f, 0.0f, 1.0f },
		    { "chkMute", "Mute Output", "", win98ElemType_e::CHECKBOX, 3, 0, 0, 0, 1, 0, 0, 10, false },

		    { "lblAbout1", "Violet Win98 Immediate/Retained Hybrid GUI", "", win98ElemType_e::LABEL, 4 },
		    { "lblAbout2", "GPU-Picked Controls & Linear Gradient Channels", "", win98ElemType_e::LABEL, 4 } };
		const auto& addedTools = gui.addWindow( std::move( toolsWin ) );
		gui.bindButton( "demoTools", "btnToast", []() { VIOLET_LOG( "Win98 button clicked!" ); } );
		gui.bindButton( "demoTools", "navHome", [ this ]() {
			if ( auto* w = gui.getWindow( "demoTools" ) ) w->activeTab = 0;
		} );

		win98Window_t pickWin{};
		pickWin.id	  = "pickInspectorWin";
		pickWin.title	  = "GPU Picking & Element Inspector";
		pickWin.x	  = addedTools.x + addedTools.w + 24;
		pickWin.y	  = 24;
		pickWin.w	  = 460;
		pickWin.h	  = 436;
		pickWin.resizable = true;
		pickWin.minW	  = 320;
		pickWin.minH	  = 240;
		pickWin.elements  = { { "drpTarget",
					"Inspect Window",
					"",
					win98ElemType_e::DROPDOWN,
					0,
					0,
					0,
					0,
					1,
					0,
					0,
					10,
					false,
					false,
					"",
					{ "demoTools", "pickInspectorWin" } },
				      { "pickLayout", "Element Layout & Pick IDs", "", win98ElemType_e::PICK_INSPECTOR, 0, 0, 0.55f } };
		gui.addWindow( std::move( pickWin ) );
	}

	void onUpdate( float ) override {
		float phase = 0.5f + 0.5f * std::sin( float( vkCtx.frameNumber ) * 0.03f );
		gui.setFloat( "demoTools", "prgBar", phase );
	}

	void onRecord( VkCommandBuffer cmd ) override {
		VkClearColorValue bg{ { 0.032f, 0.024f, 0.056f, 1.0f } };
		VkClearColorValue clearPick{};
		auto range = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		vk::syncImage( cmd, pickImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &bg, 1, &range );
		vkCmdClearColorImage( cmd, pickImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearPick, 1, &range );
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		vk::transitionImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
	}
};

} // namespace

VIOLET_REGISTER_DEMO( "Win98 Tool Window", "Tabbed Win98 GUI with GPU-picked sliders, gradients & pick inspector", "win98Gui.png", win98Demo_t,
		      "projects/Demos/Win98ToolWindow/win98Demo.cpp", "src/win98Gui.h", "shaders/core/win98.vert", "shaders/core/win98.frag" );
