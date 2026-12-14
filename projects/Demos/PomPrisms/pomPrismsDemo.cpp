#include "engine.h"
namespace {
struct pomPrismsDemo_t : public engineBase_t {
	std::vector< pbrMaterialSet_t > mats;
	float orbitYaw	 = 0.42f;
	float orbitPitch = 0.58f;
	float zoomScale	 = 1.05f;

	void onInit() override {
		mats = prismRenderer_t::loadMaterialLibrary( textures, PROJECT_ROOT_DIR "/third_party/violet_basic_materials-src/materials" );
		if ( mats.empty() )
			mats.push_back(
			    { "Procedural Noise", bindless::INVALID_HANDLE, prismRenderer_t::generateOctaveNoiseTexture( textures, "prismNoise" ) } );

		std::vector< std::string > matNames;
		for ( const auto& m : mats )
			matNames.push_back( m.name );

		win98Window_t win{};
		win.id	     = "prismControls";
		win.title    = "POM Prisms // Controls";
		win.x	     = 28;
		win.y	     = 28;
		win.w	     = 320;
		win.elements = { { "drpMat", "Material", "", win98ElemType_e::DROPDOWN, 0, 0, 0, 0, 1, 0, 0, 10, false, false, "", matNames },
				 { "sldHeight", "Extrusion Height", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.14f, 0.02f, 0.30f },
				 { "sldAmp", "Displacement Amp", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.85f, 0.05f, 1.00f },
				 { "chkSpin", "Auto-Rotate Turntable", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, true },
				 { "chkWire", "Show Prism Wireframe [B]", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, false } };
		gui.addWindow( std::move( win ) );
		bindKey( KEY_B, "B", "toggleWire", "Toggle prism wireframe outlines",
			 [ this ]() { gui.setInt( "prismControls", "chkWire", gui.getInt( "prismControls", "chkWire" ) ? 0 : 1 ); } );
	}
	void onUpdate( float dt ) override {
		bool overUi = ( gui.dragWin >= 0 || gui.resizeWin >= 0 || gui.activePick != 0 || codeInspector.resizing ||
				codeInspector.isMouseInside( input ) );
		if ( !terminal.active && !overUi ) {
			if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_ON ) {
				vec2 delta = input.getMouseDelta();
				orbitYaw -= delta.x * 0.008f;
				orbitPitch = std::clamp( orbitPitch - delta.y * 0.008f, -1.35f, 1.35f );
			}
			vec2 wheel = input.getMouseWheel();
			if ( wheel.y != 0.0f ) zoomScale = std::clamp( zoomScale * std::pow( 1.12f, wheel.y ), 0.35f, 2.5f );
			if ( input.getState4( KEY_R ) == KEYSTATE_RISING ) {
				orbitYaw   = 0.42f;
				orbitPitch = 0.58f;
				zoomScale  = 1.05f;
			}
		}
		if ( gui.getInt( "prismControls", "chkSpin" ) != 0 ) orbitYaw += dt * 0.45f;

		int matIdx    = std::clamp( gui.getInt( "prismControls", "drpMat" ), 0, std::max( 0, int( mats.size() ) - 1 ) );
		float height  = gui.getFloat( "prismControls", "sldHeight" ) * zoomScale;
		float amp     = gui.getFloat( "prismControls", "sldAmp" );
		bool showWire = ( gui.getInt( "prismControls", "chkWire" ) != 0 );

		float cosY = std::cos( orbitYaw ), sinY = std::sin( orbitYaw );
		float cosP = std::cos( orbitPitch ), sinP = std::sin( orbitPitch );
		auto xformPoint = [ & ]( glm::vec3 p ) -> glm::vec3 {
			glm::vec3 q = p * zoomScale;
			// Yaw around Y
			glm::vec3 yRot( q.x * cosY - q.z * sinY, q.y, q.x * sinY + q.z * cosY );
			// Pitch around X (positive pitch tilts far +Z upward toward -Y so top surface faces viewer)
			return { yRot.x, yRot.y * cosP - yRot.z * sinP + 0.06f, yRot.y * sinP + yRot.z * cosP - 0.15f };
		};

		std::vector< prismParam_t > list;
		prismParam_t::appendQuad( list, xformPoint( { -0.74f, 0.0f, 0.74f } ), xformPoint( { 0.74f, 0.0f, 0.74f } ),
					  xformPoint( { 0.74f, 0.0f, -0.74f } ), xformPoint( { -0.74f, 0.0f, -0.74f } ), height, mats[ matIdx ], amp,
					  1.5f, 0u, true );

		lines.beginFrame();
		if ( showWire ) {
			std::vector< lineVert_t > wireVerts;
			for ( const auto& pr : list )
				pr.appendWireframeLines( wireVerts, { 0.85f, 0.65f, 1.0f, 0.70f } );
			lines.append( wireVerts );
		}
		lines.flush( vkCtx.frameNumber );

		for ( int i = 0; i < 16; ++i )
			list.push_back( {} );
		prisms.upload( list );
	}
	void onRecord( VkCommandBuffer cmd ) override {
		VkClearColorValue bg{ { 0.032f, 0.024f, 0.056f, 1.0f } };
		VkClearDepthStencilValue clearDepth{ 0.0f, 0 };
		auto colorRange = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		auto depthRange = vk::subresourceRange( VK_IMAGE_ASPECT_DEPTH_BIT );
		vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		vk::syncImage( cmd, depthImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true );
		vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &bg, 1, &colorRange );
		vkCmdClearDepthStencilImage( cmd, depthImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearDepth, 1, &depthRange );
		prisms.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, 2u, uint32_t( vkCtx.frameNumber ) );
		if ( gui.getInt( "prismControls", "chkWire" ) )
			lines.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
};
} // namespace
VIOLET_REGISTER_DEMO( "POM Prisms", "Parallax occlusion mapped extruded triangular prisms", "pomPrisms.png", pomPrismsDemo_t,
		      "projects/Demos/PomPrisms/pomPrismsDemo.cpp", "src/prismRenderer.h", "shaders/core/prismMesh.vert",
		      "shaders/core/prismMesh.frag" );
