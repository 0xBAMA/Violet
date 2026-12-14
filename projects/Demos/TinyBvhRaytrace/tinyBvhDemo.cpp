#include "bvhSystem.h"
#include "engine.h"
#include <stb_image.h>

namespace {

struct tinyBvhDemo_t : public engineBase_t {
	bvhAccel_t bvh;
	uint32_t logoTexId = bindless::INVALID_HANDLE;

	void onInit() override {
		bvh.init( &vkCtx, 64 );
		int w = 0, h = 0, ch = 0;
		if ( stbi_uc* px = stbi_load( PROJECT_ROOT_DIR "/projects/Demos/DvdBounce/dvd-logo-png-transparent.png", &w, &h, &ch, 4 ) ) {
			image4u_t img{ uint32_t( w ), uint32_t( h ), px };
			stbi_image_free( px );
			logoTexId = textures.uploadRGBA8( "bvhDvdQuadTex", img );
		}
		computeConfig_t cfg{};
		cfg.name	= "TinyBvhDemo";
		cfg.shaderPath	= PROJECT_ROOT_DIR "/projects/Demos/TinyBvhRaytrace/shaders/bvhInset.comp";
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ & ]() { return resource_t( &drawImage ); } },
				    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ & ]() { return resource_t( bvh.activeNodeBuffer() ); } },
				    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ & ]() { return resource_t( bvh.activePrimBuffer() ); } } };
		pipelines.add( cfg );
	}

	void onUpdate( float ) override {
		bvh.clear();
		float t = float( vkCtx.frameNumber ) * 0.015f;

		// Alpha-masked textured plane (DVD logo quad)
		glm::vec3 qU = glm::normalize( glm::vec3( std::cos( t * 0.55f ), 0.0f, std::sin( t * 0.55f ) ) );
		glm::vec3 qV( 0.0f, 1.0f, 0.0f );
		bvh.addPrimitive(
		    bvhPrimitive_t::makeTexturedQuad( { 0.0f, 0.0f, 0.12f }, qU, 0.36f, qV, 0.20f, logoTexId, { 1.0f, 0.90f, 0.45f }, 1u, 0.25f ) );

		// Three orbiting spheres
		for ( int i = 0; i < 3; ++i ) {
			float ang     = t + float( i ) * 2.094395f;
			glm::vec3 col = 0.55f + 0.45f * glm::cos( 6.28318f * ( float( i ) * 0.33f + glm::vec3( 0.0f, 0.33f, 0.67f ) ) );
			bvh.addPrimitive( bvhPrimitive_t::makeSphere(
			    { std::cos( ang ) * 0.46f, std::sin( ang ) * 0.36f, std::sin( ang * 1.5f ) * 0.18f }, 0.11f, col, uint32_t( 2 + i ) ) );
		}

		// Two spherical caps (meniscus lens shapes)
		glm::vec3 lensN1 = glm::normalize( glm::vec3( std::sin( t * 0.7f ), -0.55f, -std::cos( t * 0.7f ) ) );
		glm::vec3 lensN2 = glm::normalize( glm::vec3( -std::cos( t * 0.6f ), 0.55f, -std::sin( t * 0.6f ) ) );
		bvh.addPrimitive( bvhPrimitive_t::makeSphericalCap( { -0.36f, 0.04f, -0.06f }, 0.22f, lensN1, 0.68f, { 0.72f, 0.55f, 1.00f }, 5u ) );
		bvh.addPrimitive( bvhPrimitive_t::makeSphericalCap( { 0.38f, -0.04f, -0.06f }, 0.20f, lensN2, 0.65f, { 1.00f, 0.76f, 0.32f }, 6u ) );

		// Orbiting capsules & tapered capped cones
		for ( int i = 0; i < 3; ++i ) {
			float ang = -t * 0.85f + float( i ) * 2.094395f;
			glm::vec3 ctr( std::cos( ang ) * 0.38f, std::sin( ang ) * 0.32f, -0.10f );
			glm::vec3 dir = glm::normalize( glm::vec3( -std::sin( ang ), std::cos( ang ), 0.45f ) );
			glm::vec3 col = 0.55f + 0.45f * glm::cos( 6.28318f * ( float( i ) * 0.33f + 0.16f + glm::vec3( 0.0f, 0.33f, 0.67f ) ) );
			if ( i == 1 )
				bvh.addPrimitive(
				    bvhPrimitive_t::makeCapsule( ctr - dir * 0.11f, ctr + dir * 0.11f, 0.045f, col, uint32_t( 7 + i ) ) );
			else
				bvh.addPrimitive(
				    bvhPrimitive_t::makeCappedCone( ctr - dir * 0.12f, 0.075f, ctr + dir * 0.12f, 0.012f, col, uint32_t( 7 + i ) ) );
		}

		bvh.rebuildAndUpload();
		if ( auto* bp = pipelines.get( "TinyBvhDemo" ) ) {
			bp->descriptors[ 1 ].size = bvh.nodeBytes();
			bp->descriptors[ 2 ].size = bvh.primBytes();
		}

		if ( text.fonts.count( "term" ) ) {
			auto* hudBg = text.getLayer( "bvhHudBg" );
			auto* hudFg = text.getLayer( "bvhHudFg" );
			if ( !hudBg ) hudBg = &text.addLayer( "bvhHudBg", "term", { 0, 0 }, 20 );
			if ( !hudFg ) hudFg = &text.addLayer( "bvhHudFg", "term", { 0, 0 }, 21 );
			hudBg->clear();
			hudFg->clear();
			uint32_t x0 = hudFg->cols / 2 + 2;
			uint32_t y0 = hudFg->rows / 2 + 2;
			uint32_t x1 = hudFg->cols - 3;
			uint32_t y1 = hudFg->rows - 3;
			if ( x1 > x0 + 24 && y1 > y0 + 11 ) {
				hudFg->drawBox( { x0, y0 }, { x1, y1 }, { 135, 95, 220 }, true );
				hudFg->writeString( { x0 + 2, y0 }, " TINYBVH ACCELERATION TELEMETRY ", { 225, 200, 255 } );
				hudFg->writeFmt( { x0 + 2, y0 + 2 }, { 130, 225, 245 }, "Primitives   : {} (Quad, Spheres, Caps, Cones)",
						 bvh.stats.primCount );
				hudFg->writeFmt( { x0 + 2, y0 + 3 }, { 165, 235, 195 }, "BVH Nodes    : {} ({} leaves, max depth {})",
						 bvh.stats.nodeCount, bvh.stats.leafCount, bvh.stats.maxDepth );
				hudFg->writeFmt( { x0 + 2, y0 + 4 }, { 245, 200, 110 }, "SAH Cost     : {:.2f}", bvh.stats.sahCost );
				hudFg->writeFmt( { x0 + 2, y0 + 5 }, { 215, 185, 255 }, "CPU Build    : {:.3f} ms", bvh.stats.buildMs );
				hudFg->writeString( { x0 + 2, y0 + 7 }, "Quadrants    : [TL] Depth    [TR] Surface Normals", { 185, 180, 210 } );
				hudFg->writeString( { x0 + 2, y0 + 8 }, "               [BL] Albedo   [BR] BVH Telemetry", { 185, 180, 210 } );
			}
		}
	}

	void onRecord( VkCommandBuffer cmd ) override {
		if ( auto* bp = pipelines.get( "TinyBvhDemo" ) ) {
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
			bp->pushConstants.param0 = 0u;
			bp->pushConstants.param1 = ( drawExtent.width & 0xFFFFu ) | ( ( drawExtent.height & 0xFFFFu ) << 16u );
			bp->computeCfg.dispatch	 = [ ext = drawExtent ]( VkCommandBuffer c ) {
				 vkCmdDispatch( c, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1u );
			};
			bp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, bvh.stats.nodeCount, uint32_t( vkCtx.frameNumber ) );
		}
	}

	void onShutdown() override { bvh.shutdown(); }
};

} // namespace

VIOLET_REGISTER_DEMO( "TinyBVH Raytrace", "GPU SAH BVH traversal with analytic custom primitives", "tinyBvh.png", tinyBvhDemo_t,
		      "projects/Demos/TinyBvhRaytrace/tinyBvhDemo.cpp", "src/bvhSystem.h", "projects/Demos/TinyBvhRaytrace/shaders/bvhInset.comp" );
