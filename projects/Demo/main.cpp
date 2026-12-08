#include "bvhSystem.h"
#include "engine.h"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fmt/format.h>
#include <stb_image.h>
#include <vector>

struct violetApp_t : public engineBase_t {
	uint32_t badgeTexId = bindless::INVALID_HANDLE;
	glm::vec2 logoPos   = glm::vec2( 0.35f, 0.35f );
	glm::vec2 logoVel   = glm::vec2( 0.38f, 0.29f );
	uint32_t bounceTint = 0x12345678u;

	bvhAccel_t bvh;
	glm::vec2 insetPos = glm::vec2( 0.28f, 0.28f );
	glm::vec2 insetVel = glm::vec2( 0.23f, 0.19f );

	struct demoBall_t {
		glm::vec3 pos, vel;
		float radius;
		glm::vec3 color;
	};
	std::vector< demoBall_t > demoBalls;
	std::vector< spherePoint_t > demoSphereScratch;
	std::vector< capsuleParam_t > demoConeScratch;

	void loadDvdLogo() {
		int w = 0, h = 0, channels = 0;
		stbi_uc* pixels = stbi_load( PROJECT_ROOT_DIR "/projects/Demo/dvd-logo-png-transparent.png", &w, &h, &channels, STBI_rgb_alpha );
		if ( !pixels ) return;
		image4u_t img{ uint32_t( w ), uint32_t( h ) };
		for ( int y = 0; y < h; ++y )
			for ( int x = 0; x < w; ++x ) {
				const stbi_uc* p = pixels + ( y * w + x ) * 4;
				img.setAt( uint32_t( x ), uint32_t( y ), color4u_t{ { p[ 0 ], p[ 1 ], p[ 2 ], p[ 3 ] } } );
			}
		stbi_image_free( pixels );
		badgeTexId = textures.uploadRGBA8( "dvdBadge", img );
	}

	void onInit() override {
		loadDvdLogo();
		bvh.init( &vkCtx, 64 );

		demoBalls = { { { -0.75f, 0.35f, 0.15f }, { 0.42f, -0.34f, 0.22f }, 0.055f, { 0.95f, 0.38f, 0.68f } },
			      { { 0.68f, -0.28f, -0.10f }, { -0.36f, 0.41f, 0.28f }, 0.048f, { 0.32f, 0.85f, 0.98f } },
			      { { -0.25f, -0.52f, 0.25f }, { 0.31f, 0.37f, -0.26f }, 0.062f, { 0.68f, 0.48f, 1.00f } },
			      { { 0.45f, 0.48f, -0.20f }, { -0.44f, -0.29f, 0.24f }, 0.044f, { 0.38f, 0.94f, 0.62f } },
			      { { 0.05f, 0.12f, 0.30f }, { -0.28f, 0.46f, -0.31f }, 0.052f, { 1.00f, 0.78f, 0.32f } } };

		computeConfig_t cfg{};
		cfg.name	= "Hello Compute";
		cfg.shaderPath	= PROJECT_ROOT_DIR "/projects/Demo/shaders/hello.comp";
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ & ]() { return ( resource_t( &drawImage ) ); } } };
		cfg.dispatch	= [ & ]( VkCommandBuffer cmd ) {
			   vkCmdDispatch( cmd, ( drawExtent.width + 15 ) / 16, ( drawExtent.height + 15 ) / 16, 1 );
		};
		pipelines.add( cfg );

		rasterConfig_t rasterCfg{};
		rasterCfg.name		 = "rasterDemo";
		rasterCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/Demo/shaders/rasterDemo.vert";
		rasterCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/Demo/shaders/rasterDemo.frag";
		rasterCfg.drawImage	 = &drawImage;
		rasterCfg.depthImage	 = &depthImage;
		rasterCfg.clearColor	 = false;
		rasterCfg.clearDepth	 = true;
		rasterCfg.depthTest	 = true;
		rasterCfg.depthWrite	 = true;
		rasterCfg.blendMode	 = blendMode_t::ALPHA;
		rasterCfg.dispatch	 = []( VkCommandBuffer cmd ) { vkCmdDraw( cmd, 3, 1, 0, 0 ); };

		VkImageMemoryBarrier2 colorBarrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
		colorBarrier.srcStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
		colorBarrier.srcAccessMask    = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
		colorBarrier.dstStageMask     = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
		colorBarrier.dstAccessMask    = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
		colorBarrier.oldLayout	      = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		colorBarrier.newLayout	      = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		colorBarrier.image	      = drawImage.image;
		colorBarrier.subresourceRange = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );

		VkImageMemoryBarrier2 depthBarrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
		depthBarrier.srcStageMask     = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
		depthBarrier.srcAccessMask    = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
		depthBarrier.dstStageMask     = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
		depthBarrier.dstAccessMask    = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
		depthBarrier.oldLayout	      = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		depthBarrier.newLayout	      = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		depthBarrier.image	      = depthImage.image;
		depthBarrier.subresourceRange = vk::subresourceRange( VK_IMAGE_ASPECT_DEPTH_BIT );

		rasterCfg.dynamicImageBarriers = { { &drawImage, colorBarrier }, { &depthImage, depthBarrier } };
		pipelines.add( rasterCfg );

		rasterConfig_t dvdCfg{};
		dvdCfg.name	      = "dvdLogo";
		dvdCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/Demo/shaders/dvdLogo.vert";
		dvdCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/Demo/shaders/dvdLogo.frag";
		dvdCfg.drawImage      = &drawImage;
		dvdCfg.depthImage     = &depthImage;
		dvdCfg.clearColor     = false;
		dvdCfg.clearDepth     = false;
		dvdCfg.depthTest      = true;
		dvdCfg.depthWrite     = true;
		dvdCfg.blendMode      = blendMode_t::ALPHA;
		dvdCfg.dispatch	      = []( VkCommandBuffer cmd ) { vkCmdDraw( cmd, 6, 1, 0, 0 ); };
		pipelines.add( dvdCfg );

		rasterConfig_t icoCfg{};
		icoCfg.name	      = "icosahedronLines";
		icoCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/Demo/shaders/icosahedron.vert";
		icoCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/Demo/shaders/icosahedron.frag";
		icoCfg.drawImage      = &drawImage;
		icoCfg.depthImage     = &depthImage;
		icoCfg.topology	      = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
		icoCfg.clearColor     = false;
		icoCfg.clearDepth     = false;
		icoCfg.depthTest      = true;
		icoCfg.depthWrite     = true;
		icoCfg.blendMode      = blendMode_t::ALPHA;
		icoCfg.dispatch	      = []( VkCommandBuffer cmd ) { vkCmdDraw( cmd, 60, 4, 0, 0 ); };
		pipelines.add( icoCfg );

		computeConfig_t bvhCfg{};
		bvhCfg.name	   = "bvhInset";
		bvhCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/Demo/shaders/bvhInset.comp";
		bvhCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ & ]() { return resource_t( &drawImage ); } },
				       { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ & ]() { return resource_t( bvh.activeNodeBuffer() ); } },
				       { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ & ]() { return resource_t( bvh.activePrimBuffer() ); } } };
		VkImageMemoryBarrier2 bvhOutBarrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
		bvhOutBarrier.srcStageMask     = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		bvhOutBarrier.srcAccessMask    = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
		bvhOutBarrier.dstStageMask     = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		bvhOutBarrier.dstAccessMask    = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
		bvhOutBarrier.oldLayout	       = VK_IMAGE_LAYOUT_GENERAL;
		bvhOutBarrier.newLayout	       = VK_IMAGE_LAYOUT_GENERAL;
		bvhOutBarrier.subresourceRange = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		bvhCfg.dynamicImageBarriers    = { { &drawImage, bvhOutBarrier } };
		pipelines.add( bvhCfg );
	}
	void onUpdate( float dt ) override {
		constexpr glm::vec2 halfExt( 0.16f, 0.10f );
		logoPos += logoVel * dt;
		bool hit = false;
		if ( logoPos.x - halfExt.x < 0.0f ) {
			logoPos.x = halfExt.x;
			logoVel.x = -logoVel.x;
			hit	  = true;
		}
		if ( logoPos.x + halfExt.x > 1.0f ) {
			logoPos.x = 1.0f - halfExt.x;
			logoVel.x = -logoVel.x;
			hit	  = true;
		}
		if ( logoPos.y - halfExt.y < 0.0f ) {
			logoPos.y = halfExt.y;
			logoVel.y = -logoVel.y;
			hit	  = true;
		}
		if ( logoPos.y + halfExt.y > 1.0f ) {
			logoPos.y = 1.0f - halfExt.y;
			logoVel.y = -logoVel.y;
			hit	  = true;
		}
		if ( hit ) bounceTint = genSeed();

		constexpr glm::vec2 insetHalf( 0.24f, 0.24f );
		insetPos += insetVel * dt;
		if ( insetPos.x - insetHalf.x < 0.02f ) {
			insetPos.x = 0.02f + insetHalf.x;
			insetVel.x = -insetVel.x;
		}
		if ( insetPos.x + insetHalf.x > 0.98f ) {
			insetPos.x = 0.98f - insetHalf.x;
			insetVel.x = -insetVel.x;
		}
		if ( insetPos.y - insetHalf.y < 0.02f ) {
			insetPos.y = 0.02f + insetHalf.y;
			insetVel.y = -insetVel.y;
		}
		if ( insetPos.y + insetHalf.y > 0.98f ) {
			insetPos.y = 0.98f - insetHalf.y;
			insetVel.y = -insetVel.y;
		}

		if ( !walrus.active ) {
			float clampedDt = std::min( dt, 0.05f );
			demoSphereScratch.clear();
			for ( auto& b : demoBalls ) {
				b.pos += b.vel * clampedDt;
				if ( b.pos.x < -1.15f || b.pos.x > 1.15f ) {
					b.pos.x = std::clamp( b.pos.x, -1.15f, 1.15f );
					b.vel.x = -b.vel.x;
				}
				if ( b.pos.y < -0.78f || b.pos.y > 0.78f ) {
					b.pos.y = std::clamp( b.pos.y, -0.78f, 0.78f );
					b.vel.y = -b.vel.y;
				}
				if ( b.pos.z < -0.45f || b.pos.z > 0.55f ) {
					b.pos.z = std::clamp( b.pos.z, -0.45f, 0.55f );
					b.vel.z = -b.vel.z;
				}
				demoSphereScratch.push_back( { glm::vec4( b.pos, b.radius ), glm::vec4( b.color, 1.0f ) } );
			}
			spheres.upload( demoSphereScratch );

			demoConeScratch.clear();
			float t	       = float( vkCtx.frameNumber ) * 0.022f;
			float zeroPick = capsuleParam_t::encodePick( 0u );
			for ( int i = 0; i < 4; ++i ) {
				float ph = float( i ) * 1.5707963f;
				glm::vec3 ctr( std::sin( t * 0.85f + ph ) * 0.85f, std::cos( t * 0.68f + ph * 1.3f ) * 0.55f,
					       std::sin( t * 0.55f + ph ) * 0.30f );
				glm::vec3 axis =
				    glm::normalize( glm::vec3( std::cos( t + ph ), std::sin( t * 1.2f + ph ), std::cos( t * 0.7f - ph ) ) );
				float halfLen = 0.14f + 0.03f * std::sin( t * 1.5f + ph );
				glm::vec3 col = 0.55f + 0.45f * glm::cos( 6.2831853f * ( float( i ) * 0.25f + glm::vec3( 0.0f, 0.33f, 0.67f ) ) );
				demoConeScratch.push_back( { glm::vec4( ctr - axis * halfLen, 0.042f ), glm::vec4( ctr + axis * halfLen, zeroPick ),
							     glm::vec4( col, 0.008f ), glm::vec4( col, 1.0f ) } );
			}
			capsules.upload( demoConeScratch );

			bvh.clear();
			bvh.ingestSpheres( demoSphereScratch, 10u );
			bvh.ingestCapsules( demoConeScratch, 30u );

			glm::vec3 capAxis = glm::normalize( glm::vec3( std::cos( t * 0.9f ), std::sin( t * 0.7f ), -0.55f ) );
			bvh.addPrimitive( bvhPrimitive_t::makeSphericalCap( glm::vec3( 0.0f, 0.0f, 0.05f ), 0.24f, capAxis, 1.05f,
									    glm::vec3( 0.95f, 0.72f, 0.28f ), 50u ) );

			float qAng = t * 0.75f;
			glm::vec3 qU( std::cos( qAng ), 0.0f, std::sin( qAng ) );
			glm::vec3 qV( 0.0f, 1.0f, 0.0f );
			bvh.addPrimitive( bvhPrimitive_t::makeTexturedQuad( glm::vec3( 0.0f, -0.05f, 0.22f ), qU, 0.34f, qV, 0.22f, badgeTexId,
									    glm::vec3( 0.55f, 0.95f, 1.0f ), 60u, 0.25f ) );

			bvh.rebuildAndUpload();
			if ( auto* bp = pipelines.get( "bvhInset" ); bp && bp->descriptors.size() >= 3 ) {
				bp->descriptors[ 1 ].size = bvh.nodeBytes();
				bp->descriptors[ 2 ].size = bvh.primBytes();
			}
		}
	}

	void onRecord( VkCommandBuffer cmd ) override {
		if ( auto* pipe = pipelines.get( "Hello Compute" ) )
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		if ( auto* raster = pipelines.get( "rasterDemo" ) )
			raster->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		if ( auto* dvd = pipelines.get( "dvdLogo" ) ) {
			const uint32_t px	  = uint32_t( std::clamp( logoPos.x, 0.0f, 1.0f ) * 65535.0f );
			const uint32_t py	  = uint32_t( std::clamp( logoPos.y, 0.0f, 1.0f ) * 65535.0f );
			dvd->pushConstants.param0 = badgeTexId;
			dvd->pushConstants.param1 = ( py << 16u ) | px;
			dvd->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, bounceTint, uint32_t( vkCtx.frameNumber ) );
		}
		if ( auto* ico = pipelines.get( "icosahedronLines" ) ) {
			ico->pushConstants.param0 = drawExtent.width;
			ico->pushConstants.param1 = drawExtent.height;
			ico->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		}
		if ( !walrus.active ) {
			uint32_t s = genSeed(), f = uint32_t( vkCtx.frameNumber );
			capsules.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, s, f );
			spheres.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, 0xFFFFFFFFu, f );

			if ( auto* bp = pipelines.get( "bvhInset" ); bp && drawExtent.width > 16 && drawExtent.height > 16 ) {
				vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
				uint32_t rW		 = std::max( 64u, uint32_t( float( drawExtent.width ) * 0.48f ) );
				uint32_t rH		 = std::max( 64u, uint32_t( float( drawExtent.height ) * 0.48f ) );
				uint32_t rX		 = uint32_t( std::clamp( insetPos.x - 0.24f, 0.0f, 1.0f ) * float( drawExtent.width ) );
				uint32_t rY		 = uint32_t( std::clamp( insetPos.y - 0.24f, 0.0f, 1.0f ) * float( drawExtent.height ) );
				rX			 = std::min( rX, drawExtent.width - rW );
				rY			 = std::min( rY, drawExtent.height - rH );
				bp->pushConstants.param0 = ( rX & 0xFFFFu ) | ( ( rY & 0xFFFFu ) << 16u );
				bp->pushConstants.param1 = ( rW & 0xFFFFu ) | ( ( rH & 0xFFFFu ) << 16u );
				bp->computeCfg.dispatch	 = [ w = drawExtent.width, h = drawExtent.height ]( VkCommandBuffer c ) {
					 vkCmdDispatch( c, ( w + 15u ) / 16u, ( h + 15u ) / 16u, 1u );
				};
				bp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, bvh.stats.nodeCount, f );

				// Codepage 437 ("term") text in Quadrant 4, pixel-locked to the inset via offsetPx
				auto& hud    = text.addLayer( "bvhHud", "term" );
				hud.visible  = true;
				hud.offsetPx = { int( rX + rW / 2u + 8u ), int( rY + rH / 2u + 8u ) };
				if ( ( f % 10u ) == 0u ) {
					hud.clear();
					const auto& st = bvh.stats;
					hud.writeString( { 0u, 0u }, "TINYBVH // GPU ACCEL", { 215, 175, 255 } );
					hud.writeFmt( { 0u, 1u }, { 145, 235, 185 }, "Prims : {}  Nodes : {}", st.primCount, st.nodeCount );
					hud.writeFmt( { 0u, 2u }, { 130, 225, 245 }, "Leaves: {}  Depth : {}", st.leafCount, st.maxDepth );
					hud.writeFmt( { 0u, 3u }, { 255, 195, 115 }, "SAH   : {:.2f}", st.sahCost );
					hud.writeFmt( { 0u, 4u }, { 255, 130, 150 }, "Build : {:.3f} ms", st.buildMs );
					hud.writeString( { 0u, 6u }, "Q1:Depth Q2:ID Q3:Nrm", { 165, 155, 195 } );
					hud.writeString( { 0u, 7u }, "Sphere+Cap+Cone+Quad", { 135, 125, 165 } );
				}
			}
		} else if ( auto* hud = text.getLayer( "bvhHud" ) ) {
			hud->visible = false;
		}
	}

	void onShutdown() override { bvh.shutdown(); }
};

int main( int argc, char* argv[] ) {
	std::filesystem::current_path( PROJECT_ROOT_DIR );
	violetApp_t app;
	if ( !app.init( "Violet" ) ) return ( 1 );
	app.mainLoop();
	app.shutdown();
	return ( 0 );
}
