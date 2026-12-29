#ifndef SIMULATORMODE_H
#define SIMULATORMODE_H

#include "inputHandler.h"
#include "lens.h"
#include "vk/pipelineManager.h"
#include "win98Gui.h"
#include <cstring>

struct alignas( 16 ) simUbo_t {
	glm::vec4 simMeta{ 800.0f, 140.0f, 0.0f, 1.0f };
	glm::vec4 lensMeta{ 50.0f, 0.0f, 36.0f, 24.0f };
	glm::vec4 renderMeta{ 1280.0f, 720.0f, 0.0f, 0.0f };
	glm::uvec4 fontMeta{ 0xFFFFFFFFu, 0u, 0u, 0u };
	gpuInterfaceDescription_t interfaces[ MAX_LENS_INTERFACES ]{};
};

struct simulatorMode_t {
	bool active = false;
	uint32_t sampleIdx = 0;
	uint32_t cp437TexId = bindless::INVALID_HANDLE;
	glm::vec4 lastParams{ -1.0f };
	float lastFocusWl = -1.0f;
	int lastPattern = -1;
	lens_t* lens = nullptr;
	win98Manager_t* gui = nullptr;
	vulkanContext_t* vkCtx = nullptr;
	pipelineManager_t* pipes = nullptr;
	allocatedBuffer_t ubo{};
	allocatedImage_t simImg{};

	void ensureSimImage( VkExtent2D ext ) {
		if ( ext.width == 0 || ext.height == 0 || !vkCtx ) return;
		if ( simImg.image != VK_NULL_HANDLE && simImg.extent.width == ext.width && simImg.extent.height == ext.height ) return;
		vkDeviceWaitIdle( vkCtx->device );
		if ( simImg.image != VK_NULL_HANDLE ) vkCtx->destroyImage( simImg );
		simImg = vkCtx->createImage( { ext.width, ext.height, 1 }, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, "LensSimAccum" );
		if ( pipes )
			if ( auto* p = pipes->get( "LensSim2D" ) ) p->rasterCfg.drawImage = &simImg;
		sampleIdx = 0;
	}
	void init( vulkanContext_t& ctx, pipelineManager_t& pm, win98Manager_t& guiMgr, lens_t& sharedLens ) {
		vkCtx = &ctx;
		pipes = &pm;
		gui = &guiMgr;
		lens = &sharedLens;
		ubo = vkCtx->createBuffer( sizeof( simUbo_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "LensSimUBO" );
		ensureSimImage( { gui->drawImage->extent.width, gui->drawImage->extent.height } );
		rasterConfig_t cfg{};
		cfg.name = "LensSim2D";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/fullscreen.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/iso12233.frag";
		cfg.drawImage = &simImg;
		cfg.blendMode = blendMode_t::ALPHA;
		cfg.depthTest = cfg.depthWrite = false;
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( simUbo_t ), 0, [ this ]() { return resource_t( ubo.buffer ); } } };
		cfg.dispatch = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
		pipes->add( cfg );

		win98Window_t w{ "lensSimWin", "2D Optical Simulator", 28, 36, 360, 460, false, false, false, false };
		w.elements.push_back( { "radPatIso", "Pattern: ISO 12233 Chart", "pattern", win98ElemType_e::RADIO, 0, 0, 0.0f, 0.0f, 1.0f, 1 } );
		w.elements.push_back( { "radPatUsaf", "Pattern: USAF 1951 Target", "pattern", win98ElemType_e::RADIO, 0, 0, 0.0f, 0.0f, 1.0f, 0 } );
		w.elements.push_back( { "radPatMacbeth", "Pattern: Macbeth ColorChecker", "pattern", win98ElemType_e::RADIO, 0, 0, 0.0f, 0.0f, 1.0f, 0 } );
		w.elements.push_back( { "radPatWindmill", "Pattern: Colorful Windmill", "pattern", win98ElemType_e::RADIO, 0, 0, 0.0f, 0.0f, 1.0f, 0 } );
		w.elements.push_back( { "radPatKoana", "Pattern: Koana JIS B 7174", "pattern", win98ElemType_e::RADIO, 0, 0, 0.0f, 0.0f, 1.0f, 0 } );
		w.elements.push_back( { "sldChartDist", "Chart Distance (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 800.0f, 120.0f, 3000.0f } );
		w.elements.push_back( { "sldChartScale", "Chart Scale (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 140.0f, 20.0f, 800.0f } );
		w.elements.push_back( { "sldFocusAdj", "Focus Adjust (mm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.0f, -25.0f, 25.0f } );
		w.elements.push_back( { "sldApScale", "Aperture Scale", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.15f, 1.0f } );
		w.elements.push_back( { "sldFocusWl", "Focus Wavelength (nm)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 546.1f, 380.0f, 780.0f } );
		w.elements.push_back( { "chkRawChart", "Show Raw Analytic ISO 12233 Chart", "", win98ElemType_e::CHECKBOX } );
		w.elements.push_back( { "btnAutofocus", "Autofocus (or Shift+Click Viewport)", "", win98ElemType_e::BUTTON } );
		w.elements.push_back( { "btnSimReset", "Reset Accumulation", "", win98ElemType_e::BUTTON } );
		gui->addWindow( std::move( w ) );
		gui->bindButton( "lensSimWin", "btnAutofocus", [ this ]() { triggerAutofocus(); } );
		gui->bindButton( "lensSimWin", "btnSimReset", [ this ]() { sampleIdx = 0; } );
	}
	void triggerAutofocus() {
		if ( !lens || !gui || lens->interfaces.empty() ) return;
		const float dist = gui->getFloat( "lensSimWin", "sldChartDist" );
		const float wlNm = gui->getFloat( "lensSimWin", "sldFocusWl" );
		const auto par = lens->computeParaxialMetrics( wlNm * 0.001f );
		const float shift = lens->estimateFocusAdjust( dist, wlNm * 0.001f );
		gui->setFloat( "lensSimWin", "sldFocusAdj", shift );
		sampleIdx = 0;
		VIOLET_LOG( "AF Step 1: dist={:.1f}mm, wl={:.1f}nm, ap={:.2f}x", dist, wlNm, lens->apertureAdjust );
		VIOLET_LOG( "AF Step 2: EFL={:.3f}mm, BFL={:.3f}mm, lastThick={:.3f}mm", par.efl, par.bfl, lens->interfaces.back().thickness );
		VIOLET_LOG( "AF Step 3: Solved RMS focusAdjust = {:.4f} mm", shift );
	}
	void setActive( bool en ) {
		active = en;
		sampleIdx = 0;
		if ( gui )
			if ( auto* w = gui->getWindow( "lensSimWin" ) ) w->visible = en;
	}
	void update( const inputHandler_t& input, bool captureKbd, bool captureMouse ) {
		if ( !active || captureKbd || captureMouse ) return;
		if ( input.shiftHeld() && input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING ) triggerAutofocus();
	}
	void render( VkCommandBuffer cmd, pipelineManager_t& pm, VkDevice dev, descriptorAllocator_t& alloc, VkExtent2D ext, uint32_t seed, uint32_t frame ) {
		if ( !lens || !gui || !ubo.info.pMappedData ) return;
		ensureSimImage( ext );
		const glm::vec4 curP{ gui->getFloat( "lensSimWin", "sldChartDist" ), gui->getFloat( "lensSimWin", "sldChartScale" ), gui->getFloat( "lensSimWin", "sldFocusAdj" ), gui->getFloat( "lensSimWin", "sldApScale" ) };
		const bool raw = gui->getInt( "lensSimWin", "chkRawChart" ) != 0;
		const int pat = ( gui->getInt( "lensSimWin", "radPatKoana" ) != 0 ) ? 4 : ( ( gui->getInt( "lensSimWin", "radPatWindmill" ) != 0 ) ? 3 : ( ( gui->getInt( "lensSimWin", "radPatMacbeth" ) != 0 ) ? 2 : ( ( gui->getInt( "lensSimWin", "radPatUsaf" ) != 0 ) ? 1 : 0 ) ) );
		const float wlNm = gui->getFloat( "lensSimWin", "sldFocusWl" );
		if ( curP != lastParams || wlNm != lastFocusWl || pat != lastPattern ) {
			sampleIdx = 0;
			lastParams = curP;
			lastFocusWl = wlNm;
			lastPattern = pat;
		}
		lens->focusAdjust = curP.z;
		lens->apertureAdjust = curP.w;
		const gpuLensDescription_t packed = lens->packGpuDescription();
		simUbo_t data{ curP, { packed.totalSystemThickness, packed.numElements, packed.filmSize.x, packed.filmSize.y }, { float( ext.width ), float( ext.height ), float( sampleIdx ), raw ? 1.0f : 0.0f }, { cp437TexId, uint32_t( pat ), 0u, 0u } };
		std::memcpy( data.interfaces, packed.interfaces, sizeof( data.interfaces ) );
		std::memcpy( ubo.info.pMappedData, &data, sizeof( data ) );
		if ( auto* p = pm.get( "LensSim2D" ) ) {
			p->rasterCfg.clearColor = ( sampleIdx == 0 || raw );
			p->invoke( cmd, dev, alloc, seed, frame );
		}
		vk::transitionImage( cmd, simImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
		vk::transitionImage( cmd, *gui->drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		vk::copyImage( cmd, simImg.image, gui->drawImage->image, ext, ext, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_FILTER_NEAREST );
		vk::transitionImage( cmd, *gui->drawImage, VK_IMAGE_LAYOUT_GENERAL );
		++sampleIdx;
	}
	void shutdown() {
		if ( vkCtx && simImg.image ) {
			vkCtx->destroyImage( simImg );
			simImg = {};
		}
		if ( vkCtx && ubo.buffer ) {
			vkCtx->destroyBuffer( ubo );
			ubo = {};
		}
	}
};
#endif