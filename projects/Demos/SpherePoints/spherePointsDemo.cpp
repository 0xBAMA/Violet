#include "engine.h"
namespace {
struct spherePointsDemo_t : public engineBase_t {
	struct ball_t {
		glm::vec3 pos;
		glm::vec3 vel;
		float radius;
		glm::vec3 color;
		float alpha;
	};

	std::vector< ball_t > balls = { { { -0.55f, 0.30f, 0.10f }, { 0.40f, -0.30f, 0.20f }, 0.11f, { 0.95f, 0.38f, 0.68f }, 1.0f },
					{ { 0.55f, -0.20f, -0.10f }, { -0.35f, 0.40f, 0.25f }, 0.10f, { 0.32f, 0.85f, 0.98f }, 1.0f },
					{ { -0.15f, -0.38f, 0.20f }, { 0.30f, 0.35f, -0.25f }, 0.12f, { 0.68f, 0.48f, 1.00f }, 0.55f },
					{ { 0.25f, 0.28f, -0.18f }, { -0.28f, -0.32f, 0.18f }, 0.09f, { 0.35f, 0.95f, 0.65f }, 1.0f } };

	void onInit() override {
		win98Window_t win{};
		win.id	     = "sphereControls";
		win.title    = "Sphere Points // Controls";
		win.x	     = 28;
		win.y	     = 28;
		win.w	     = 310;
		win.elements = { { "chkBounds", "Show Bounding Wireframes [B]", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, true },
				 { "sldRadScale", "Radius Multiplier", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 1.0f, 0.4f, 2.0f } };
		gui.addWindow( std::move( win ) );
		bindKey( KEY_B, "B", "toggleBounds", "Toggle sphere bounding wireframes",
			 [ this ]() { gui.setInt( "sphereControls", "chkBounds", gui.getInt( "sphereControls", "chkBounds" ) ? 0 : 1 ); } );
	}

	void onUpdate( float dt ) override {
		bool showBounds = ( gui.getInt( "sphereControls", "chkBounds" ) != 0 );
		float radMul	= gui.getFloat( "sphereControls", "sldRadScale" );
		float zeroPick	= lineVert_t::encodePick( 0u );

		std::vector< spherePoint_t > pts;
		lines.beginFrame();

		for ( auto& ball : balls ) {
			ball.pos += ball.vel * std::min( dt, 0.05f );
			for ( int axis = 0; axis < 3; ++axis ) {
				if ( std::abs( ball.pos[ axis ] ) > 0.68f ) {
					ball.pos[ axis ] = std::clamp( ball.pos[ axis ], -0.68f, 0.68f );
					ball.vel[ axis ] = -ball.vel[ axis ];
				}
			}
			float scaledR = ball.radius * radMul;
			pts.push_back( { glm::vec4( ball.pos, scaledR ), glm::vec4( ball.color, ball.alpha ) } );

			if ( showBounds ) {
				glm::vec3 ext( scaledR + 0.004f );
				glm::vec3 bMin	       = ball.pos - ext;
				glm::vec3 bMax	       = ball.pos + ext;
				glm::vec3 corners[ 8 ] = { { bMin.x, bMin.y, bMin.z }, { bMax.x, bMin.y, bMin.z }, { bMax.x, bMax.y, bMin.z },
							   { bMin.x, bMax.y, bMin.z }, { bMin.x, bMin.y, bMax.z }, { bMax.x, bMin.y, bMax.z },
							   { bMax.x, bMax.y, bMax.z }, { bMin.x, bMax.y, bMax.z } };
				const int edges[ 24 ]  = { 0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6, 6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7 };
				std::vector< lineVert_t > boxLines;
				for ( int k = 0; k < 24; ++k ) {
					boxLines.push_back( { glm::vec4( corners[ edges[ k ] ], zeroPick ), glm::vec4( ball.color, 0.70f ) } );
				}
				lines.append( boxLines );
			}
		}
		lines.flush( vkCtx.frameNumber );
		spheres.upload( pts );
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
		spheres.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, 0xFFFFFFFFu, uint32_t( vkCtx.frameNumber ) );
		if ( gui.getInt( "sphereControls", "chkBounds" ) )
			lines.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
};
} // namespace
VIOLET_REGISTER_DEMO( "Sphere Points", "Depth-correct analytic point-sprite spheres with Bayer dither", "spherePoints.png", spherePointsDemo_t,
		      "projects/Demos/SpherePoints/spherePointsDemo.cpp", "shaders/core/spherePoint.vert", "shaders/core/spherePoint.frag" );
