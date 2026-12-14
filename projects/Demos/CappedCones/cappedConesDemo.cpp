#include "engine.h"
namespace {
struct cappedConesDemo_t : public engineBase_t {
	void onInit() override {
		win98Window_t win{};
		win.id	     = "coneControls";
		win.title    = "Capped Cones // Controls";
		win.x	     = 28;
		win.y	     = 28;
		win.w	     = 310;
		win.elements = { { "chkBounds", "Show Tight Frustum Bounds [B]", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, true },
				 { "sldTipR", "Tip Radius (rB)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.01f, 0.0f, 0.08f },
				 { "sldBaseR", "Base Radius (rA)", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.075f, 0.01f, 0.12f } };
		gui.addWindow( std::move( win ) );
		bindKey( KEY_B, "B", "toggleBounds", "Toggle bounding box outlines",
			 [ this ]() { gui.setInt( "coneControls", "chkBounds", gui.getInt( "coneControls", "chkBounds" ) ? 0 : 1 ); } );
	}
	void onUpdate( float ) override {
		bool showBounds = ( gui.getInt( "coneControls", "chkBounds" ) != 0 );
		float radA	= gui.getFloat( "coneControls", "sldBaseR" );
		float radB	= gui.getFloat( "coneControls", "sldTipR" );
		std::vector< capsuleParam_t > caps;
		lines.beginFrame();
		float t	       = float( vkCtx.frameNumber ) * 0.022f;
		float zeroPick = lineVert_t::encodePick( 0u );
		for ( int i = 0; i < 5; ++i ) {
			float ph = float( i ) * 1.2566f;
			glm::vec3 ctr( std::sin( t * 0.85f + ph ) * 0.55f - 0.18f, std::cos( t * 0.68f + ph ) * 0.45f,
				       std::sin( t * 0.55f + ph ) * 0.25f );
			glm::vec3 ax  = glm::normalize( glm::vec3( std::cos( t + ph ), std::sin( t * 1.2f + ph ), std::cos( t * 0.7f - ph ) ) );
			glm::vec3 col = 0.55f + 0.45f * glm::cos( 6.28318f * ( float( i ) * 0.2f + glm::vec3( 0.0f, 0.33f, 0.67f ) ) );
			glm::vec3 ptA = ctr - ax * 0.18f;
			glm::vec3 ptB = ctr + ax * 0.18f;
			caps.push_back( { glm::vec4( ptA, radA ), glm::vec4( ptB, 0.0f ), glm::vec4( col, radB ), glm::vec4( col, 1.0f ) } );

			if ( showBounds ) {
				float boxRA  = radA + 0.004f;
				float boxRB  = radB + 0.004f;
				glm::vec3 up = glm::normalize( glm::vec3( 1.0f, 1.0f, 1.0f ) );
				if ( std::abs( glm::dot( ax, up ) ) > 0.999f ) up = glm::normalize( glm::vec3( 1.0f, 1.0f, 0.0f ) );
				glm::vec3 dirU = glm::normalize( glm::cross( up, ax ) );
				glm::vec3 dirV = glm::normalize( glm::cross( ax, dirU ) );
				glm::vec3 eA   = ptA - ax * boxRA;
				glm::vec3 eB   = ptB + ax * boxRB;
				glm::vec3 uA = dirU * boxRA, vA = dirV * boxRA;
				glm::vec3 uB = dirU * boxRB, vB = dirV * boxRB;
				glm::vec3 c[ 8 ]   = { eA - uA - vA, eA + uA - vA, eA + uA + vA, eA - uA + vA,
						       eB - uB - vB, eB + uB - vB, eB + uB + vB, eB - uB + vB };
				const int ed[ 24 ] = { 0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6, 6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7 };
				std::vector< lineVert_t > boxLines;
				for ( int k = 0; k < 24; ++k )
					boxLines.push_back( { glm::vec4( c[ ed[ k ] ], zeroPick ), glm::vec4( col, 0.75f ) } );
				lines.append( boxLines );
			}
		}
		lines.flush( vkCtx.frameNumber );
		capsules.upload( caps );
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
		capsules.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
		if ( gui.getInt( "coneControls", "chkBounds" ) )
			lines.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
};
} // namespace
VIOLET_REGISTER_DEMO( "Capped Cones", "Ray-cast analytic tapered capsules & round cones", "cappedCones.png", cappedConesDemo_t,
		      "projects/Demos/CappedCones/cappedConesDemo.cpp", "shaders/core/capsuleBounds.comp", "shaders/core/capsuleBox.vert",
		      "shaders/core/capsuleBox.frag" );
