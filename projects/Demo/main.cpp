#include "engine.h"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <filesystem>
#include <stb_image.h>
#include <vector>

struct violetApp_t : public engineBase_t {
	uint32_t badgeTexId = bindless::INVALID_HANDLE;
	glm::vec2 logoPos   = glm::vec2( 0.35f, 0.35f );
	glm::vec2 logoVel   = glm::vec2( 0.38f, 0.29f );
	uint32_t bounceTint = 0x12345678u;

	void loadDvdLogo() {
		int w = 0, h = 0, channels = 0;
		stbi_uc* pixels = stbi_load( PROJECT_ROOT_DIR "/projects/Demo/dvd-logo-png-transparent.png", &w, &h, &channels, STBI_rgb_alpha );
		if ( !pixels ) {
			fmt::print( "[Texture] Failed to load dvd-logo-png-transparent.png\n" );
			return;
		}

		image4u_t img{ uint32_t( w ), uint32_t( h ) };
		for ( int y = 0; y < h; ++y ) {
			for ( int x = 0; x < w; ++x ) {
				const stbi_uc* p = pixels + ( y * w + x ) * 4;
				img.setAt( uint32_t( x ), uint32_t( y ), color4u_t{ { p[ 0 ], p[ 1 ], p[ 2 ], p[ 3 ] } } );
			}
		}
		stbi_image_free( pixels );

		badgeTexId = textures.uploadRGBA8( "dvdBadge", img );
	}

	void onInit() override {
		loadDvdLogo();
		std::vector< std::filesystem::path > fontPaths;
		const std::filesystem::path fontsDir = PROJECT_ROOT_DIR "/assets";
		if ( std::filesystem::exists( fontsDir ) ) {
			for ( const auto& entry : std::filesystem::directory_iterator( fontsDir ) ) {
				if ( entry.is_regular_file() && entry.path().extension() == ".png" ) {
					fontPaths.push_back( entry.path() );
				}
			}
		}
		std::sort( fontPaths.begin(), fontPaths.end() );
		for ( const auto& fp : fontPaths ) {
			text.registerFont( fp.stem().string(), fp.generic_string() );
		}
		if ( !fontPaths.empty() ) {
			text.addLayer( "hud", fontPaths.front().stem().string() );
		}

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

		updateDemoSpheres( 0.0f );
	}

	void updateDemoSpheres( float t ) {
		std::vector< spherePoint_t > pts;
		for ( int i = 0; i < 64; ++i ) {
			float u = float( i ) / 64.0f, th = u * 18.849556f + t * 0.72f, ro = 0.22f + 0.42f * u;
			glm::vec3 pos( std::cos( th ) * ro, ( u - 0.5f ) * 0.95f, std::sin( th ) * ro );
			float r	      = 0.025f + 0.055f * ( 0.5f + 0.5f * std::sin( float( i ) * 1.7f ) );
			float a	      = 0.25f + 0.75f * ( float( i % 8 ) / 7.0f );
			glm::vec3 col = 0.55f + 0.45f * glm::cos( 6.2831853f * ( u + glm::vec3( 0.0f, 0.33f, 0.67f ) ) );
			pts.push_back( { glm::vec4( pos, r ), glm::vec4( col, a ) } );
		}
		spheres.upload( pts );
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
		updateDemoSpheres( float( vkCtx.frameNumber ) * 0.016f );
	}

	void onRecord( VkCommandBuffer cmd ) override {
		if ( auto* pipe = pipelines.get( "Hello Compute" ) ) {
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		}
		if ( auto* raster = pipelines.get( "rasterDemo" ) ) {
			raster->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
		}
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
		spheres.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, genSeed(), uint32_t( vkCtx.frameNumber ) );
		if ( auto* hud = text.getLayer( "hud" ) ) {
			hud->clear();
			hud->drawBox( { 1, 1 }, { 34, 6 }, { 175, 115, 255 } );
			hud->writeFmt( { 3, 2 }, { 255, 255, 255 }, "VIOLET // FRAME {:06d}", vkCtx.frameNumber );
			int pulse = int( 127.5f + 127.5f * std::sin( float( vkCtx.frameNumber ) * 0.05f ) );
			hud->writeFmt( { 3, 3 }, { pulse, 255 - pulse, 220 }, "DVD POS: ({:.2f}, {:.2f})", logoPos.x, logoPos.y );
			hud->writeFmt( { 3, 4 }, { 130, 240, 170 }, "ANGLES : \xE0=60\xF8 \xE1=90\xF8 \xE2=30\xF8" );
		}
	}
};

int main( int argc, char* argv[] ) {
	std::filesystem::current_path( PROJECT_ROOT_DIR );
	violetApp_t app;
	if ( !app.init( "Violet" ) ) return ( 1 );
	app.mainLoop();
	app.shutdown();
	return ( 0 );
}
