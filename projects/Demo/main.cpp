#include "bvhSystem.h"
#include "codeInspector.h"
#include "dynaPaint.h"
#include "engine.h"
#include "gaussianSplats.h"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fmt/format.h>
#include <stb_image.h>
#include <string_view>
#include <vector>

struct violetApp_t : public engineBase_t {
	static constexpr int GRID_ROWS	= 3;
	static constexpr int GRID_COLS	= 4;
	static constexpr int TILE_COUNT = GRID_ROWS * GRID_COLS;

	enum demoId_e : int {
		DEMO_GRADIENT	  = 0,
		DEMO_TRIANGLE	  = 1,
		DEMO_ICOSAHEDRON  = 2,
		DEMO_DVD	  = 3,
		DEMO_SPHERES	  = 4,
		DEMO_CONES	  = 5,
		DEMO_BVH	  = 6,
		DEMO_WALRUS	  = 7,
		DEMO_WIN98	  = 8,
		DEMO_PRISMS	  = 9,
		DEMO_PAINT	  = 10,
		DEMO_SPLATS	  = 11,
		DEMO_ACTIVE_COUNT = 12
	};

	static constexpr std::array< std::string_view, TILE_COUNT > TILE_LABELS = {
	    "Compute Gradient",	 "RGB Triangle", "Line Icosahedron", "Bouncing DVD (Texture Demo)",
	    "Sphere Points",	 "Capped Cones", "TinyBVH Raytrace", "Walrus File Tree",
	    "Win98 Tool Window", "POM Prisms",	 "DynaDraw Paint",   "Gaussian Splats" };
	static constexpr std::array< std::string_view, DEMO_ACTIVE_COUNT > TILE_TAGS = {
	    "gradient", "triangle", "icosahedron", "dvd", "spheres", "cones", "bvh", "walrus", "win98", "prisms", "paint", "splats" };
	codeInspector_t codeInspector;
	dynaPaintApp_t dynaPaint;
	gaussianSplatApp_t gaussianSplats;

	struct tileRect_t {
		uint32_t x = 0, y = 0, w = 1, h = 1;
	};

	int activeTile	  = -1;
	bool tileExpanded = false;
	int hoveredTile	  = -1;
	float expandT	  = 0.0f;

	uint32_t badgeTexId	 = bindless::INVALID_HANDLE;
	uint32_t win98ThumbTexId = bindless::INVALID_HANDLE;
	glm::vec2 logoPos	 = glm::vec2( 0.35f, 0.35f );
	glm::vec2 logoVel	 = glm::vec2( 0.44f, 0.34f );
	uint32_t bounceTint	 = 0x12345678u;

	bvhAccel_t bvh;
	walrusView_t walrusPreview;
	capsuleRenderer_t previewCapsules;

	struct demoBall_t {
		glm::vec3 pos, vel;
		float radius;
		glm::vec3 color;
		float alpha;
	};
	std::vector< demoBall_t > demoBalls;
	std::vector< spherePoint_t > demoSphereScratch;
	std::vector< capsuleParam_t > demoConeScratch;
	std::vector< pbrMaterialSet_t > demoMaterials;
	std::vector< prismParam_t > demoPrismScratch;
	std::vector< lineVert_t > demoSphereLines;
	std::vector< lineVert_t > demoConeLines;
	std::vector< lineVert_t > demoPrismLines;
	std::pair< uint32_t, uint32_t > sphereLineRange{ 0, 0 }, coneLineRange{ 0, 0 }, prismLineRange{ 0, 0 };
	std::pair< uint32_t, uint32_t > demoSphereRange{ 0, 0 }, walrusSphereRange{ 0, 0 }, prismLightSphereRange{ 0, 0 };
	std::vector< spherePoint_t > demoPrismLightSpheres;
	bool debugBounds = true;
	float prismYaw	 = 0.35f;
	float prismPitch = -0.68f;
	float prismZoom	 = 1.45f;

	void buildWin98Thumbnail() {
		image4u_t font( PROJECT_ROOT_DIR "/assets/codepage437.png" );
		if ( font.getWidth() == 0 || font.getHeight() == 0 ) return;
		const int gw = int( font.getWidth() / 16 ), gh = int( font.getHeight() / 16 );
		constexpr uint32_t W = 400, H = 225;
		image4u_t img{ W, H };
		auto fill = [ & ]( int x0, int y0, int w, int h, color4u_t c ) {
			for ( int y = std::max( 0, y0 ); y < std::min< int >( H, y0 + h ); ++y )
				for ( int x = std::max( 0, x0 ); x < std::min< int >( W, x0 + w ); ++x )
					img.setAt( uint32_t( x ), uint32_t( y ), c );
		};
		auto bevel = [ & ]( int x, int y, int w, int h, color4u_t face, bool sunken = false ) {
			color4u_t hi{ { 255, 255, 255, 255 } }, sh{ { 32, 32, 32, 255 } }, mid{ { 128, 128, 128, 255 } };
			fill( x, y, w, h, face );
			fill( x, y, w, 1, sunken ? mid : hi );
			fill( x, y, 1, h, sunken ? mid : hi );
			fill( x, y + h - 1, w, 1, sunken ? hi : sh );
			fill( x + w - 1, y, 1, h, sunken ? hi : sh );
		};
		// 2x downsampled 8x16 CP437 glyphs -> crisp 4x8 mini-text (no tinyFont)
		auto drawMiniStr = [ & ]( int px, int py, std::string_view txt, color4u_t col ) {
			for ( size_t i = 0; i < txt.size(); ++i ) {
				uint8_t ch = uint8_t( txt[ i ] );
				int gx = ( ch % 16 ) * gw, gy = ( ch / 16 ) * gh;
				for ( int dy = 0; dy < gh / 2; ++dy ) {
					for ( int dx = 0; dx < gw / 2; ++dx ) {
						int lum = int( font.getAt( gx + dx * 2, gy + dy * 2 )[ 0 ] ) +
							  int( font.getAt( gx + dx * 2 + 1, gy + dy * 2 )[ 0 ] ) +
							  int( font.getAt( gx + dx * 2, gy + dy * 2 + 1 )[ 0 ] ) +
							  int( font.getAt( gx + dx * 2 + 1, gy + dy * 2 + 1 )[ 0 ] );
						if ( lum > 360 ) {
							int tx = px + int( i ) * ( gw / 2 ) + dx, ty = py + dy;
							if ( tx >= 0 && tx < int( W ) && ty >= 0 && ty < int( H ) )
								img.setAt( uint32_t( tx ), uint32_t( ty ), col );
						}
					}
				}
			}
		};
		fill( 0, 0, W, H, { { 14, 11, 24, 255 } } );
		color4u_t face{ { 192, 192, 192, 255 } }, navy{ { 0, 0, 132, 255 } }, white{ { 255, 255, 255, 255 } }, black{ { 12, 12, 12, 255 } };
		// Left mini-window: Win98 Host (Primary) with "Click me!"
		bevel( 18, 28, 148, 86, face );
		fill( 21, 31, 142, 13, navy );
		drawMiniStr( 24, 34, "Win98 Host (Primary)", white );
		bevel( 151, 33, 10, 9, face );
		drawMiniStr( 25, 50, "Primary non-closeable", black );
		drawMiniStr( 25, 61, "Press to open demo:", black );
		bevel( 25, 76, 134, 15, face );
		drawMiniStr( 72, 80, "Click me!", black );
		// Right mini-window: Violet // Win98 Demo Window
		bevel( 178, 20, 204, 184, face );
		fill( 181, 23, 198, 13, navy );
		drawMiniStr( 184, 26, "Violet // Win98 Demo Window", white );
		bevel( 367, 25, 10, 9, face );
		const char* tabs[ 5 ] = { "Widgets", "Sliders", "Dropdown", "Inputs", "Status" };
		for ( int t = 0; t < 5; ++t ) {
			int r = t / 3, c = t % 3;
			bevel( 182 + c * 65, 39 + r * 13, 63, 13, face );
			drawMiniStr( 186 + c * 65, 42 + r * 13, tabs[ t ], black );
		}
		bevel( 182, 66, 196, 132, face );
		drawMiniStr( 188, 74, "Sprite Nav Buttons:", black );
		for ( int b = 0; b < 4; ++b )
			bevel( 188 + b * 16, 86, 14, 13, face );
		bevel( 188, 105, 184, 14, face );
		drawMiniStr( 194, 108, "Button: Trigger Toast Log", black );
		bevel( 188, 126, 9, 9, white, true );
		drawMiniStr( 202, 127, "Checkbox: Depth of Field", black );
		bevel( 188, 142, 9, 9, white, true );
		drawMiniStr( 202, 143, "Radio 1: Analytic Raycast", black );
		bevel( 188, 158, 9, 9, white, true );
		drawMiniStr( 202, 159, "Radio 2: Wireframe Mesh", black );
		win98ThumbTexId = textures.uploadRGBA8( "win98MenuThumb", img );
	}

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

	tileRect_t computeGridTileRect( int idx, VkExtent2D ext ) const {
		const float W	   = float( std::max( 1u, ext.width ) );
		const float H	   = float( std::max( 1u, ext.height ) );
		const float aspect = W / H;

		const float padX   = W * 0.045f;
		const float padTop = std::max( 56.0f, H * 0.068f );
		const float padBot = H * 0.055f;
		const float gapX   = W * 0.032f;
		const float gapY   = H * 0.068f; // leaves room below each card for its caption

		const float availW = std::max( 32.0f, W - 2.0f * padX - float( GRID_COLS - 1 ) * gapX );
		const float availH = std::max( 32.0f, H - padTop - padBot - float( GRID_ROWS - 1 ) * gapY );

		float cardW = availW / float( GRID_COLS );
		float cardH = cardW / aspect;
		if ( cardH * float( GRID_ROWS ) > availH ) {
			cardH = availH / float( GRID_ROWS );
			cardW = cardH * aspect;
		}

		const float totalW = float( GRID_COLS ) * cardW + float( GRID_COLS - 1 ) * gapX;
		const float totalH = float( GRID_ROWS ) * cardH + float( GRID_ROWS - 1 ) * gapY;
		const float startX = ( W - totalW ) * 0.5f;
		const float startY = padTop + std::max( 0.0f, ( H - padTop - padBot - totalH ) * 0.5f );

		const int row = idx / GRID_COLS;
		const int col = idx % GRID_COLS;
		const float x = startX + float( col ) * ( cardW + gapX );
		const float y = startY + float( row ) * ( cardH + gapY );

		return tileRect_t{ uint32_t( std::round( x ) ), uint32_t( std::round( y ) ), std::max( 4u, uint32_t( std::round( cardW ) ) ),
				   std::max( 4u, uint32_t( std::round( cardH ) ) ) };
	}

	tileRect_t getTileRect( int idx, VkExtent2D ext ) const {
		tileRect_t base = computeGridTileRect( idx, ext );
		if ( idx != activeTile || expandT <= 0.001f ) return base;
		const float t = expandT * expandT * ( 3.0f - 2.0f * expandT );
		const float x = glm::mix( float( base.x ), 0.0f, t );
		const float y = glm::mix( float( base.y ), 0.0f, t );
		const float w = glm::mix( float( base.w ), float( ext.width ), t );
		const float h = glm::mix( float( base.h ), float( ext.height ), t );
		return tileRect_t{ uint32_t( std::round( x ) ), uint32_t( std::round( y ) ), std::max( 4u, uint32_t( std::round( w ) ) ),
				   std::max( 4u, uint32_t( std::round( h ) ) ) };
	}

	void invokeScopedGraphics( VkCommandBuffer cmd, pipeline_t* pipe, const tileRect_t& r, uint32_t seed, uint32_t frame ) {
		if ( !pipe ) return;
		pipe->rasterCfg.getRenderResolution = [ r ]() { return VkExtent2D{ r.x + r.w, r.y + r.h }; };
		auto origDispatch		    = pipe->rasterCfg.dispatch;
		pipe->rasterCfg.dispatch	    = [ r, origDispatch ]( VkCommandBuffer c ) {
			   VkViewport vp{ float( r.x ), float( r.y ), float( r.w ), float( r.h ), 0.0f, 1.0f };
			   VkRect2D sc{ { int32_t( r.x ), int32_t( r.y ) }, { r.w, r.h } };
			   vkCmdSetViewport( c, 0, 1, &vp );
			   vkCmdSetScissor( c, 0, 1, &sc );
			   if ( origDispatch ) origDispatch( c );
		};
		pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, seed, frame );
		pipe->rasterCfg.dispatch	    = origDispatch;
		pipe->rasterCfg.getRenderResolution = nullptr;
	}
	void onInit() override {
		loadDvdLogo();
		buildWin98Thumbnail();
		dynaPaint.init( &vkCtx, &pipelines, &gui, &text, textures );
		gaussianSplats.init( &vkCtx, &pipelines, &gui, &text, textures, &drawImage, &pickImage, &depthImage, &bindless );
		gui.postRender = [ this ]( VkCommandBuffer cmd, frameData_t& fd ) {
			if ( dynaPaint.open && !terminal.active )
				dynaPaint.recordCanvasPasses( cmd, fd.descriptors, drawImage, genSeed(), uint32_t( vkCtx.frameNumber ) );
		};
		// @demo_begin(prisms)
		demoMaterials =
		    prismRenderer_t::loadMaterialLibrary( textures, PROJECT_ROOT_DIR "/third_party/violet_basic_materials-src/materials" );
		if ( demoMaterials.empty() ) demoMaterials = prismRenderer_t::loadMaterialLibrary( textures, PROJECT_ROOT_DIR "/assets/materials" );
		if ( demoMaterials.empty() ) {
			uint32_t nid = prismRenderer_t::generateOctaveNoiseTexture( textures, "prismOctaveNoise", 256, 5 );
			demoMaterials.push_back(
			    { "OctaveNoise", bindless::INVALID_HANDLE, nid, bindless::INVALID_HANDLE, bindless::INVALID_HANDLE } );
		}
		// @demo_end(prisms)
		// @demo_begin(bvh)
		bvh.init( &vkCtx, 64 );
		// @demo_end(bvh)
		previewCapsules.init( &vkCtx, &pipelines, &drawImage, &depthImage, &pickImage, 512 );
		// @demo_begin(walrus)
		walrusPreview.open( PROJECT_ROOT_DIR, walrusMode_e::SOURCE_LINES, true );
		walrusPreview.active	    = false;
		walrusPreview.sphereOffsetX = 0.0f;
		walrusPreview.sphereScale   = 0.92f;
		// @demo_end(walrus)
		// @demo_begin(spheres)
		demoBalls = { { { -0.72f, 0.32f, 0.12f }, { 0.42f, -0.34f, 0.22f }, 0.085f, { 0.95f, 0.38f, 0.68f }, 1.00f },
			      { { 0.65f, -0.26f, -0.08f }, { -0.36f, 0.41f, 0.28f }, 0.075f, { 0.32f, 0.85f, 0.98f }, 1.00f },
			      { { -0.22f, -0.45f, 0.22f }, { 0.31f, 0.37f, -0.26f }, 0.095f, { 0.68f, 0.48f, 1.00f }, 0.55f },
			      { { 0.42f, 0.42f, -0.18f }, { -0.44f, -0.29f, 0.24f }, 0.072f, { 0.38f, 0.94f, 0.62f }, 1.00f },
			      { { 0.05f, 0.10f, 0.26f }, { -0.28f, 0.46f, -0.31f }, 0.088f, { 1.00f, 0.78f, 0.32f }, 0.42f },
			      { { -0.45f, -0.15f, -0.15f }, { 0.35f, 0.25f, 0.19f }, 0.082f, { 0.98f, 0.45f, 0.35f }, 0.65f } };
		// @demo_end(spheres)
		// @demo_begin(gradient)
		computeConfig_t cfg{};
		cfg.name	= "Hello Compute";
		cfg.shaderPath	= PROJECT_ROOT_DIR "/projects/Demo/shaders/hello.comp";
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ & ]() { return ( resource_t( &drawImage ) ); } } };
		pipelines.add( cfg );
		// @demo_end(gradient)
		// @demo_begin(triangle)
		rasterConfig_t rasterCfg{};
		rasterCfg.name		 = "rasterDemo";
		rasterCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/Demo/shaders/rasterDemo.vert";
		rasterCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/Demo/shaders/rasterDemo.frag";
		rasterCfg.drawImage	 = &drawImage;
		rasterCfg.depthImage	 = &depthImage;
		rasterCfg.clearColor	 = false;
		rasterCfg.clearDepth	 = false;
		rasterCfg.depthTest	 = false;
		rasterCfg.depthWrite	 = false;
		rasterCfg.blendMode	 = blendMode_t::ALPHA;
		rasterCfg.dispatch	 = []( VkCommandBuffer cmd ) { vkCmdDraw( cmd, 3, 1, 0, 0 ); };
		pipelines.add( rasterCfg );
		// @demo_end(triangle)
		// @demo_begin(dvd)
		rasterConfig_t dvdCfg{};
		dvdCfg.name	      = "dvdLogo";
		dvdCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/Demo/shaders/dvdLogo.vert";
		dvdCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/Demo/shaders/dvdLogo.frag";
		dvdCfg.drawImage      = &drawImage;
		dvdCfg.depthImage     = &depthImage;
		dvdCfg.clearColor     = false;
		dvdCfg.clearDepth     = false;
		dvdCfg.depthTest      = false;
		dvdCfg.depthWrite     = false;
		dvdCfg.blendMode      = blendMode_t::ALPHA;
		dvdCfg.dispatch	      = []( VkCommandBuffer cmd ) { vkCmdDraw( cmd, 6, 1, 0, 0 ); };
		pipelines.add( dvdCfg );
		// @demo_end(dvd)
		// @demo_begin(icosahedron)
		rasterConfig_t icoCfg{};
		icoCfg.name	      = "icosahedronLines";
		icoCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/Demo/shaders/icosahedron.vert";
		icoCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/Demo/shaders/icosahedron.frag";
		icoCfg.drawImage      = &drawImage;
		icoCfg.depthImage     = &depthImage;
		icoCfg.topology	      = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
		icoCfg.clearColor     = false;
		icoCfg.clearDepth     = false;
		icoCfg.depthTest      = false;
		icoCfg.depthWrite     = false;
		icoCfg.blendMode      = blendMode_t::ALPHA;
		icoCfg.dispatch	      = []( VkCommandBuffer cmd ) { vkCmdDraw( cmd, 60, 1, 0, 0 ); };
		pipelines.add( icoCfg );
		// @demo_end(icosahedron)
		// @demo_begin(bvh)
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
		// @demo_end(bvh)
		if ( text.registerFont( "term", PROJECT_ROOT_DIR "/assets/codepage437.png" ) ) {
			text.addLayer( "demoCodeBg", "term", { 0, 0 }, 30 );
			text.addLayer( "demoCodeFg", "term", { 0, 0 }, 31 );
			text.addLayer( "demoLabels", "term" );
			text.addLayer( "demoHeader", "term" ).scale = 2;
		}

		// @demo_begin(win98)
		win98Window_t launcherWin{};
		launcherWin.id	      = "win98Launcher";
		launcherWin.title     = "Win98 Host (Primary)";
		launcherWin.x	      = 72;
		launcherWin.y	      = 72;
		launcherWin.w	      = 270;
		launcherWin.h	      = 148;
		launcherWin.visible   = false;
		launcherWin.closeable = false;
		launcherWin.elements  = { { "lblHost1", "Primary non-closeable window.", "", win98ElemType_e::LABEL, 0 },
					  { "lblHost2", "Press below to open demo:", "", win98ElemType_e::LABEL, 0 },
					  { "btnOpenDemo", "         Click me!         ", "", win98ElemType_e::BUTTON, 0 } };
		gui.addWindow( std::move( launcherWin ) );

		win98Window_t toolWin{};
		toolWin.id	  = "demoTools";
		toolWin.title	  = "Violet // Win98 Demo Window";
		toolWin.x	  = 370;
		toolWin.y	  = 72;
		toolWin.w	  = 390;
		toolWin.h	  = 430;
		toolWin.visible	  = false;
		toolWin.closeable = true;
		toolWin.tabs	  = { "Widgets", "Sliders", "Dropdown", "Inputs", "Status" };
		toolWin.elements  = {
		     { "lblNav", "Sprite Nav Buttons (Back/Fwd/Up/Home):", "", win98ElemType_e::LABEL, 0 },
		     { "navBack", "", "", win98ElemType_e::NAV_BUTTON, 0, 1u },
		     { "navFwd", "", "", win98ElemType_e::NAV_BUTTON, 0, 2u },
		     { "navUp", "", "", win98ElemType_e::NAV_BUTTON, 0, 3u },
		     { "navHome", "", "", win98ElemType_e::NAV_BUTTON, 0, 4u },
		     { "btnHello", "Button: Trigger Toast Log", "", win98ElemType_e::BUTTON, 0 },
		     { "chkDof", "Checkbox: Enable Depth of Field", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, true },
		     { "radA", "Radio 1: Analytic Raycast", "modeGrp", win98ElemType_e::RADIO, 0, 0, 0, 0, 1, 1 },
		     { "radB", "Radio 2: Wireframe Mesh", "modeGrp", win98ElemType_e::RADIO, 0, 0, 0, 0, 1, 0 },
		     { "lblSld", "Linear-Gradient Picking Sliders:", "", win98ElemType_e::LABEL, 1 },
		     { "sldSpeed", "Float Slider (Speed)", "", win98ElemType_e::SLIDER_FLOAT, 1, 0, 1.0f, 0.0f, 4.0f },
		     { "sldCount", "Int Slider (Count)", "", win98ElemType_e::SLIDER_INT, 1, 0, 6.0f, 1.0f, 24.0f, 6 },
		     { "lblDd", "Combo Dropdown Selector:", "", win98ElemType_e::LABEL, 2 },
		     { "ddPreset",
		       "Render Preset",
		       "",
		       win98ElemType_e::DROPDOWN,
		       2,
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
		       { "Violet Dusk", "Cyber Rose", "Classic Win98", "Monochrome" } },
		     { "lblTxt", "Editable CP437 Text Field:", "", win98ElemType_e::LABEL, 3 },
		     { "txtTag", "Window Tag", "", win98ElemType_e::TEXT_INPUT, 3, 0, 0, 0, 1, 0, 0, 10, false, false, "VioletTool_01" },
		     { "lblPrg", "Progress Bar Indicator (68%):", "", win98ElemType_e::LABEL, 4 },
		     { "prgLoad", "Progress", "", win98ElemType_e::PROGRESS, 4, 0, 0.68f, 0.0f, 1.0f } };
		gui.addWindow( std::move( toolWin ) );

		win98Window_t inspWin{};
		inspWin.id	  = "win98Inspector";
		inspWin.title	  = "Interface Picking Inspector";
		inspWin.x	  = 44;
		inspWin.y	  = 236;
		inspWin.w	  = 340;
		inspWin.h	  = 284;
		inspWin.minW	  = 280;
		inspWin.minH	  = 210;
		inspWin.visible	  = false;
		inspWin.closeable = true;
		inspWin.resizable = true;
		inspWin.elements  = { { "ddInspectWin",
					"Active Window",
					"",
					win98ElemType_e::DROPDOWN,
					0,
					0,
					0,
					0,
					1,
					1,
					0,
					10,
					false,
					false,
					"",
					{ "win98Launcher", "demoTools", "win98Inspector" } },
				      { "pickVizBox", "", "", win98ElemType_e::PICK_INSPECTOR, 0 } };
		gui.addWindow( std::move( inspWin ) );
		gui.bindButton( "win98Launcher", "btnOpenDemo", [ this ]() {
			if ( auto* tw = gui.getWindow( "demoTools" ); tw && !tw->visible ) {
				tw->visible = true;
				VIOLET_LOG( "Opened Win98 Demo Window" );
			}
		} );
		gui.bindButton( "demoTools", "btnHello",
				[ this ]() { VIOLET_LOG( "Win98 button clicked! Preset={}", gui.getInt( "demoTools", "ddPreset" ) ); } );
		gui.bindButton( "demoTools", "navHome", [ this ]() {
			gui.setFloat( "demoTools", "sldSpeed", 1.0f );
			VIOLET_LOG( "Reset slider speed to 1.0" );
		} );
		// @demo_end(win98)
		codeInspector.parseFile( PROJECT_ROOT_DIR "/projects/Demo/main.cpp" );
		codeInspector.appendShaderFile( "gradient", PROJECT_ROOT_DIR "/projects/Demo/shaders/hello.comp" );
		codeInspector.appendShaderFile( "triangle", PROJECT_ROOT_DIR "/projects/Demo/shaders/rasterDemo.vert" );
		codeInspector.appendShaderFile( "triangle", PROJECT_ROOT_DIR "/projects/Demo/shaders/rasterDemo.frag" );
		codeInspector.appendShaderFile( "icosahedron", PROJECT_ROOT_DIR "/projects/Demo/shaders/icosahedron.vert" );
		codeInspector.appendShaderFile( "icosahedron", PROJECT_ROOT_DIR "/projects/Demo/shaders/icosahedron.frag" );
		codeInspector.appendShaderFile( "dvd", PROJECT_ROOT_DIR "/projects/Demo/shaders/dvdLogo.vert" );
		codeInspector.appendShaderFile( "dvd", PROJECT_ROOT_DIR "/projects/Demo/shaders/dvdLogo.frag" );
		codeInspector.appendShaderFile( "spheres", PROJECT_ROOT_DIR "/shaders/core/spherePoint.vert" );
		codeInspector.appendShaderFile( "spheres", PROJECT_ROOT_DIR "/shaders/core/spherePoint.frag" );
		codeInspector.appendShaderFile( "cones", PROJECT_ROOT_DIR "/shaders/core/capsuleBounds.comp" );
		codeInspector.appendShaderFile( "cones", PROJECT_ROOT_DIR "/shaders/core/capsuleBox.vert" );
		codeInspector.appendShaderFile( "cones", PROJECT_ROOT_DIR "/shaders/core/capsuleBox.frag" );
		codeInspector.appendShaderFile( "bvh", PROJECT_ROOT_DIR "/projects/Demo/shaders/bvhInset.comp" );
		codeInspector.appendShaderFile( "prisms", PROJECT_ROOT_DIR "/shaders/core/prismMesh.vert" );
		codeInspector.appendShaderFile( "prisms", PROJECT_ROOT_DIR "/shaders/core/prismMesh.frag" );
		codeInspector.appendShaderFile( "paint", PROJECT_ROOT_DIR "/projects/Demo/shaders/paintStroke.comp" );
		codeInspector.appendShaderFile( "splats", PROJECT_ROOT_DIR "/projects/Demo/shaders/splat.vert" );
		codeInspector.appendShaderFile( "splats", PROJECT_ROOT_DIR "/projects/Demo/shaders/splat.frag" );
	}
	void onUpdate( float dt ) override {
		float targetExpand = ( activeTile >= 0 && tileExpanded ) ? 1.0f : 0.0f;
		expandT += ( targetExpand - expandT ) * std::min( 1.0f, dt * 14.0f );
		if ( std::abs( targetExpand - expandT ) < 0.002f ) {
			expandT = targetExpand;
			if ( !tileExpanded ) activeTile = -1;
		}
		if ( !terminal.active && activeTile >= 0 && tileExpanded && input.getState4( KEY_V ) == KEYSTATE_RISING ) {
			debugBounds = !debugBounds;
		}
		// Plain Escape (without Shift) returns from an expanded demo back to the 3x4 menu grid
		if ( !terminal.active && activeTile >= 0 && tileExpanded && !input.shiftHeld() && input.getState4( KEY_ESCAPE ) == KEYSTATE_RISING ) {
			if ( activeTile == DEMO_WALRUS && walrus.active ) walrus.active = false;
			if ( auto* lw = gui.getWindow( "win98Launcher" ) ) lw->visible = false;
			if ( auto* tw = gui.getWindow( "demoTools" ) ) tw->visible = false;
			if ( auto* iw = gui.getWindow( "win98Inspector" ) ) iw->visible = false;
			dynaPaint.setOpen( false );
			gaussianSplats.setOpen( false );
			tileExpanded = false;
		}
		if ( activeTile == DEMO_WIN98 && tileExpanded && expandT > 0.98f ) {
			if ( auto* lw = gui.getWindow( "win98Launcher" ) ) lw->visible = true;
			if ( auto* iw = gui.getWindow( "win98Inspector" ) ) iw->visible = true;
		}
		if ( activeTile == DEMO_WALRUS && tileExpanded && expandT > 0.98f && !walrus.active ) {
			walrus.open( PROJECT_ROOT_DIR, walrusMode_e::SOURCE_LINES, true );
		}
		bool paintActive = ( activeTile == DEMO_PAINT && tileExpanded && expandT > 0.98f );
		dynaPaint.setOpen( paintActive );
		if ( paintActive ) {
			bool blockPaint = codeInspector.resizing || codeInspector.isMouseOnEdge( input ) || codeInspector.isMouseInside( input );
			dynaPaint.updateAndLayout( dt, input, terminal.active, blockPaint, drawExtent );
			dynaPaint.handleSaveIfPending();
		}
		bool splatsActive = ( activeTile == DEMO_SPLATS && tileExpanded && expandT > 0.98f );
		gaussianSplats.setOpen( splatsActive );
		if ( splatsActive ) {
			bool blockSplats = codeInspector.resizing || codeInspector.isMouseOnEdge( input ) || codeInspector.isMouseInside( input );
			gaussianSplats.update( dt, input, terminal.active, blockSplats );
		}
		// Hit-test the 3x4 grid cards when in menu view
		hoveredTile = -1;
		if ( !terminal.active && !walrus.active && activeTile < 0 && drawExtent.width > 16 && drawExtent.height > 16 ) {
			vec2 nmp    = input.getNormalizedMousePos();
			uint32_t mx = uint32_t( std::clamp( nmp.x, 0.0f, 1.0f ) * float( drawExtent.width ) );
			uint32_t my = uint32_t( std::clamp( nmp.y, 0.0f, 1.0f ) * float( drawExtent.height ) );
			for ( int i = 0; i < DEMO_ACTIVE_COUNT; ++i ) {
				tileRect_t r = computeGridTileRect( i, drawExtent );
				if ( mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h ) {
					hoveredTile = i;
					if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING ) {
						activeTile   = i;
						tileExpanded = true;
					}
					break;
				}
			}
		}
		constexpr glm::vec2 halfExt( 0.18f, 0.11f );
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
		if ( activeTile == DEMO_PRISMS && tileExpanded && !terminal.active ) {
			if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_ON && !codeInspector.resizing &&
			     !codeInspector.isMouseOnEdge( input ) ) {
				vec2 md = input.getMouseDelta();
				prismYaw += md.x * 0.008f;
				prismPitch = std::clamp( prismPitch + md.y * 0.008f, -0.55f, 1.50f );
			}
			float wy = codeInspector.isMouseInside( input ) ? 0.0f : input.getMouseWheel().y;
			if ( wy != 0.0f ) prismZoom = std::clamp( prismZoom * std::pow( 1.12f, wy ), 0.55f, 3.20f );
		} else if ( activeTile != DEMO_PRISMS ) {
			prismYaw   = 0.52f;
			prismPitch = 0.72f;
		}
		if ( !walrus.active ) {
			float clampedDt = std::min( dt, 0.05f );
			// @demo_begin(spheres)
			demoSphereScratch.clear();
			for ( auto& b : demoBalls ) {
				b.pos += b.vel * clampedDt;
				if ( b.pos.x < -0.95f || b.pos.x > 0.95f ) {
					b.pos.x = std::clamp( b.pos.x, -0.95f, 0.95f );
					b.vel.x = -b.vel.x;
				}
				if ( b.pos.y < -0.68f || b.pos.y > 0.68f ) {
					b.pos.y = std::clamp( b.pos.y, -0.68f, 0.68f );
					b.vel.y = -b.vel.y;
				}
				if ( b.pos.z < -0.45f || b.pos.z > 0.55f ) {
					b.pos.z = std::clamp( b.pos.z, -0.45f, 0.55f );
					b.vel.z = -b.vel.z;
				}
				demoSphereScratch.push_back( { glm::vec4( b.pos, b.radius ), glm::vec4( b.color, b.alpha ) } );
			}
			demoSphereLines.clear();
			if ( debugBounds ) {
				float zp = lineVert_t::encodePick( 0u );
				glm::vec4 wCol{ 1.0f, 1.0f, 1.0f, 0.85f };
				for ( const auto& sp : demoSphereScratch ) {
					bool extZ    = ( sp.posRadius.z > 0.0f && sp.posRadius.z < 1.0f );
					float sSp    = extZ ? ( 1.0f / 1.35f ) : ( 1.0f / std::max( 0.45f, 1.35f + sp.posRadius.z * 0.55f ) );
					float sLn    = 1.0f / std::max( 0.45f, 1.35f + sp.posRadius.z * 0.55f );
					float kScale = sSp / sLn;
					float cx     = sp.posRadius.x * kScale;
					float cy     = sp.posRadius.y * kScale;
					float dxy    = std::abs( sp.posRadius.w ) * kScale;
					float z	     = sp.posRadius.z;
					glm::vec3 c0( cx - dxy, cy - dxy, z );
					glm::vec3 c1( cx + dxy, cy - dxy, z );
					glm::vec3 c2( cx + dxy, cy + dxy, z );
					glm::vec3 c3( cx - dxy, cy + dxy, z );
					auto seg = [ & ]( glm::vec3 a, glm::vec3 b ) {
						demoSphereLines.push_back( { glm::vec4( a, zp ), wCol } );
						demoSphereLines.push_back( { glm::vec4( b, zp ), wCol } );
					};
					seg( c0, c1 );
					seg( c1, c2 );
					seg( c2, c3 );
					seg( c3, c0 );
				}
			}
			// @demo_end(spheres)
			// @demo_begin(cones)
			demoConeScratch.clear();
			float t	       = float( vkCtx.frameNumber ) * 0.022f;
			float zeroPick = capsuleParam_t::encodePick( 0u );
			for ( int i = 0; i < 5; ++i ) {
				float ph = float( i ) * 1.256637f;
				glm::vec3 ctr( std::sin( t * 0.85f + ph ) * 0.72f, std::cos( t * 0.68f + ph * 1.3f ) * 0.48f,
					       std::sin( t * 0.55f + ph ) * 0.28f );
				glm::vec3 axis =
				    glm::normalize( glm::vec3( std::cos( t + ph ), std::sin( t * 1.2f + ph ), std::cos( t * 0.7f - ph ) ) );
				float halfLen = 0.18f + 0.04f * std::sin( t * 1.5f + ph );
				glm::vec3 col = 0.55f + 0.45f * glm::cos( 6.2831853f * ( float( i ) * 0.20f + glm::vec3( 0.0f, 0.33f, 0.67f ) ) );
				float rA      = 0.068f;
				float rB      = ( i % 2 == 0 ) ? 0.014f : 0.042f;
				float alpha   = ( i == 1 ) ? 0.55f : ( ( i == 3 ) ? 0.40f : 1.00f );
				demoConeScratch.push_back( { glm::vec4( ctr - axis * halfLen, rA ), glm::vec4( ctr + axis * halfLen, zeroPick ),
							     glm::vec4( col, rB ), glm::vec4( col, alpha ) } );
			}
			capsules.upload( demoConeScratch );
			demoConeLines.clear();
			if ( debugBounds ) {
				float zp = lineVert_t::encodePick( 0u );
				glm::vec4 wCol{ 1.0f, 1.0f, 1.0f, 0.80f };
				const uint32_t idx[ 36 ] = { 0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
							     2, 3, 7, 2, 7, 6, 0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5 };
				const glm::vec3 cv[ 8 ]	 = { { -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 },
							     { -1, -1, 1 },  { 1, -1, 1 },  { 1, 1, 1 },  { -1, 1, 1 } };
				for ( const auto& cp : demoConeScratch ) {
					glm::vec3 pA = glm::vec3( cp.aRadius ), pB = glm::vec3( cp.bPick );
					float rA       = cp.aRadius.w + 0.006f;
					float rB       = ( ( cp.colorAlpha.a > 0.0f ) ? cp.colorAlpha.a : cp.aRadius.w ) + 0.006f;
					glm::vec3 d    = pA - pB;
					float len      = glm::length( d );
					glm::vec3 dir  = ( len > 1e-6f ) ? ( d / len ) : glm::vec3( 0, 1, 0 );
					glm::vec3 endP = pA + dir * rA, endN = pB - dir * rB;
					float wP = 1.0f, wN = std::clamp( rA / std::max( 1e-4f, rB ), 0.05f, 20.0f );
					float w0 = 0.5f * ( wP + wN ), wx = 0.5f * ( wP - wN );
					glm::vec3 c0 = 0.5f * ( endP * wP + endN * wN ), refV = 0.5f * ( endP * wP - endN * wN );
					glm::vec3 up = glm::normalize( glm::vec3( 1.0f ) );
					if ( std::abs( glm::dot( dir, up ) ) > 0.999f ) up = glm::normalize( glm::vec3( 1, 1, 0 ) );
					glm::vec3 o1 = rA * glm::normalize( glm::cross( up, dir ) );
					glm::vec3 o2 = rA * glm::normalize( glm::cross( dir, o1 ) );
					glm::mat4 xf( glm::vec4( refV, wx ), glm::vec4( o2, 0 ), glm::vec4( o1, 0 ), glm::vec4( c0, w0 ) );
					auto xformPt = [ & ]( glm::vec3 p ) {
						glm::vec4 hp = xf * glm::vec4( p, 1.0f );
						return glm::vec3( hp ) / hp.w;
					};
					for ( int k = 0; k < 36; k += 3 ) {
						glm::vec3 v0 = xformPt( cv[ idx[ k ] ] );
						glm::vec3 v1 = xformPt( cv[ idx[ k + 1 ] ] );
						glm::vec3 v2 = xformPt( cv[ idx[ k + 2 ] ] );
						demoConeLines.push_back( { glm::vec4( v0, zp ), wCol } );
						demoConeLines.push_back( { glm::vec4( v1, zp ), wCol } );
						demoConeLines.push_back( { glm::vec4( v1, zp ), wCol } );
						demoConeLines.push_back( { glm::vec4( v2, zp ), wCol } );
						demoConeLines.push_back( { glm::vec4( v2, zp ), wCol } );
						demoConeLines.push_back( { glm::vec4( v0, zp ), wCol } );
					}
				}
			}
			// @demo_end(cones)
			// @demo_begin(prisms)
			demoPrismScratch.clear();
			demoPrismLines.clear();
			int mc	       = int( demoMaterials.size() );
			int cols       = std::max( 1, int( std::ceil( std::sqrt( float( mc ) ) ) ) );
			int rows       = ( mc + cols - 1 ) / cols;
			float tileStep = ( 1.85f / float( std::max( cols, rows ) ) ) * prismZoom;
			float spanX    = float( cols ) * tileStep;
			float spanZ    = float( rows ) * tileStep;
			glm::mat3 pr   = glm::mat3( glm::rotate( glm::mat4( 1.0f ), prismPitch, glm::vec3( 1, 0, 0 ) ) *
						    glm::rotate( glm::mat4( 1.0f ), prismYaw, glm::vec3( 0, 1, 0 ) ) );
			for ( int m = 0; m < mc; ++m ) {
				int r = m / cols, c = m % cols;
				float x0  = -spanX * 0.5f + float( c ) * tileStep + tileStep * 0.06f;
				float x1  = -spanX * 0.5f + float( c + 1 ) * tileStep - tileStep * 0.06f;
				float z0  = -spanZ * 0.5f + float( r ) * tileStep + tileStep * 0.06f;
				float z1  = -spanZ * 0.5f + float( r + 1 ) * tileStep - tileStep * 0.06f;
				size_t si = demoPrismScratch.size();
				prismParam_t::appendQuad( demoPrismScratch, pr * glm::vec3( x0, 0.04f, z0 ), pr * glm::vec3( x1, 0.04f, z0 ),
							  pr * glm::vec3( x1, 0.04f, z1 ), pr * glm::vec3( x0, 0.04f, z1 ), 0.11f * prismZoom,
							  demoMaterials[ m ], 0.90f, 1.0f, uint32_t( m + 1 ), false );
				if ( debugBounds )
					for ( size_t k = si; k < demoPrismScratch.size(); ++k )
						demoPrismScratch[ k ].appendWireframeLines( demoPrismLines, { 1.0f, 1.0f, 1.0f, 0.65f } );
			}
			pbrMaterialSet_t softMat{ "StudioSoftbox" };
			float sbW = 1.25f * prismZoom, sbD = 1.05f * prismZoom, sbY = -1.15f * prismZoom;
			prismParam_t::appendQuad( demoPrismScratch, pr * glm::vec3( -sbW, sbY, -sbD ), pr * glm::vec3( sbW, sbY, -sbD ),
						  pr * glm::vec3( sbW, sbY, sbD ), pr * glm::vec3( -sbW, sbY, sbD ), 0.01f * prismZoom, softMat, 0.5f,
						  1.0f, 0u, true );
			prisms.upload( demoPrismScratch );
			lines.beginFrame();
			sphereLineRange = lines.append( demoSphereLines );
			coneLineRange	= lines.append( demoConeLines );
			prismLineRange	= lines.append( demoPrismLines );
			lines.flush( vkCtx.frameNumber );
			demoPrismLightSpheres.clear();
			uint32_t prismOnlyCount = uint32_t( demoPrismScratch.size() );
			float lt		= float( vkCtx.frameNumber ) * 0.018f;
			for ( int i = 0; i < 16; ++i ) {
				float fi  = float( i );
				float ang = lt * ( 0.55f + 0.12f * std::fmod( fi, 4.0f ) ) + fi * 2.3999632f;
				float rad = 0.18f + 0.68f * ( ( fi * 0.3183099f + 0.17f ) - std::floor( fi * 0.3183099f + 0.17f ) );
				glm::vec3 localL( std::cos( ang ) * rad * 0.95f, ( -0.22f - 0.10f * std::sin( lt * 1.4f + fi * 1.7f ) ),
						  std::sin( ang ) * rad * 0.92f );
				glm::vec3 wPos = pr * ( localL * prismZoom );
				glm::vec3 lCol = ( ( i & 1 ) == 0 ) ? glm::vec3( 1.00f, 0.84f, 0.64f ) : glm::vec3( 0.72f, 0.88f, 1.00f );
				demoPrismLightSpheres.push_back(
				    { glm::vec4( wPos, 0.018f * std::sqrt( prismZoom ) ), glm::vec4( lCol * 1.6f, 1.0f ) } );
				prismParam_t lp{};
				lp.v0Height = glm::vec4( wPos, 1.0f );
				lp.colorAmp = glm::vec4( lCol, 1.0f );
				demoPrismScratch.push_back( lp );
			}
			prisms.upload( demoPrismScratch );
			prisms.count = prismOnlyCount;
			// @demo_end(prisms)
			// @demo_begin(bvh)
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
			// @demo_end(bvh)
			walrusPreview.orientation =
			    glm::normalize( glm::angleAxis( dt * 0.28f, glm::vec3( 0.0f, 1.0f, 0.0f ) ) * walrusPreview.orientation );
			walrusPreview.active = true;
			walrusPreview.buildPrimitives( spheres, lines, previewCapsules );
			walrusPreview.active = false;
			for ( auto& pt : walrusPreview.sphereScratch )
				pt.posRadius.z -= 0.95f;
			for ( auto& cp : walrusPreview.capsuleScratch ) {
				cp.aRadius.z -= 0.95f;
				cp.bPick.z -= 0.95f;
			}
			previewCapsules.upload( walrusPreview.capsuleScratch );

			spheres.beginFrame();
			demoSphereRange	      = spheres.append( demoSphereScratch );
			walrusSphereRange     = spheres.append( walrusPreview.sphereScratch );
			prismLightSphereRange = spheres.append( demoPrismLightSpheres );
			spheres.flush( vkCtx.frameNumber );
		}
	}
	void drawCardFrame( VkCommandBuffer cmd, const tileRect_t& r, const VkClearColorValue& bgCol, const VkClearColorValue& borderCol,
			    bool isFullscreen ) {
		if ( !isFullscreen ) {
			VkClearAttachment ca{};
			ca.aspectMask	    = VK_IMAGE_ASPECT_COLOR_BIT;
			ca.colorAttachment  = 0;
			ca.clearValue.color = borderCol;
			int32_t bx0	    = std::max( 0, int32_t( r.x ) - 1 );
			int32_t by0	    = std::max( 0, int32_t( r.y ) - 1 );
			uint32_t bw	    = std::min( drawExtent.width - uint32_t( bx0 ), r.w + 2u );
			uint32_t bh	    = std::min( drawExtent.height - uint32_t( by0 ), r.h + 2u );
			VkClearRect crB{ { { bx0, by0 }, { bw, bh } }, 0, 1 };
			vkCmdClearAttachments( cmd, 1, &ca, 1, &crB );
		}
		VkClearAttachment caFill{};
		caFill.aspectMask	= VK_IMAGE_ASPECT_COLOR_BIT;
		caFill.colorAttachment	= 0;
		caFill.clearValue.color = bgCol;
		VkClearAttachment caDepth{};
		caDepth.aspectMask		= VK_IMAGE_ASPECT_DEPTH_BIT;
		caDepth.clearValue.depthStencil = { 0.0f, 0 };
		VkClearAttachment atts[ 2 ]	= { caFill, caDepth };
		VkClearRect crF{ { { int32_t( r.x ), int32_t( r.y ) }, { r.w, r.h } }, 0, 1 };
		vkCmdClearAttachments( cmd, 2, atts, 1, &crF );
	}
	void renderDemoTile( VkCommandBuffer cmd, int idx, const tileRect_t& r, uint32_t seed, uint32_t frame, bool isFullscreen ) {
		if ( r.w < 4 || r.h < 4 ) return;
		// Clear card background & border
		vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
		vk::syncImage( cmd, depthImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, true );
		VkRenderingAttachmentInfo cAtt = vk::attachmentInfo( drawImage.imageView[ 0 ], nullptr );
		VkRenderingAttachmentInfo dAtt =
		    vk::attachmentInfo( depthImage.imageView[ 0 ], nullptr, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL );
		VkRenderingInfo ri = vk::renderingInfo( drawExtent, &cAtt, &dAtt );
		vkCmdBeginRendering( cmd, &ri );
		VkClearColorValue cardBg =
		    ( idx == DEMO_DVD ) ? VkClearColorValue{ { 1.0f, 1.0f, 1.0f, 1.0f } } : VkClearColorValue{ { 0.055f, 0.043f, 0.094f, 1.0f } };
		VkClearColorValue cardBorder =
		    ( idx == hoveredTile ) ? VkClearColorValue{ { 0.78f, 0.58f, 1.00f, 1.0f } } : VkClearColorValue{ { 0.34f, 0.25f, 0.55f, 1.0f } };
		drawCardFrame( cmd, r, cardBg, cardBorder, isFullscreen );
		vkCmdEndRendering( cmd );
		// @demo_begin(gradient)
		if ( idx == DEMO_GRADIENT ) {
			if ( auto* pipe = pipelines.get( "Hello Compute" ) ) {
				vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
				pipe->pushConstants.param0 = ( r.x & 0xFFFFu ) | ( ( r.y & 0xFFFFu ) << 16u );
				pipe->pushConstants.param1 = ( r.w & 0xFFFFu ) | ( ( r.h & 0xFFFFu ) << 16u );
				pipe->computeCfg.dispatch  = [ w = r.w, h = r.h ]( VkCommandBuffer c ) {
					 vkCmdDispatch( c, ( w + 15u ) / 16u, ( h + 15u ) / 16u, 1u );
				};
				pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, seed, frame );
			}
			// @demo_end(gradient)
			// @demo_begin(triangle)
		} else if ( idx == DEMO_TRIANGLE ) {
			invokeScopedGraphics( cmd, pipelines.get( "rasterDemo" ), r, seed, frame );
			// @demo_end(triangle)
			// @demo_begin(icosahedron)
		} else if ( idx == DEMO_ICOSAHEDRON ) {
			if ( auto* ico = pipelines.get( "icosahedronLines" ) ) {
				ico->pushConstants.param0 = r.w;
				ico->pushConstants.param1 = r.h;
				invokeScopedGraphics( cmd, ico, r, seed, frame );
			}
			// @demo_end(icosahedron)
			// @demo_begin(dvd)
		} else if ( idx == DEMO_DVD ) {
			if ( auto* dvd = pipelines.get( "dvdLogo" ) ) {
				const uint32_t px	  = uint32_t( std::clamp( logoPos.x, 0.0f, 1.0f ) * 65535.0f );
				const uint32_t py	  = uint32_t( std::clamp( logoPos.y, 0.0f, 1.0f ) * 65535.0f );
				dvd->pushConstants.param0 = badgeTexId;
				dvd->pushConstants.param1 = ( py << 16u ) | px;
				invokeScopedGraphics( cmd, dvd, r, bounceTint, frame );
			}
			// @demo_end(dvd)
			// @demo_begin(spheres)
		} else if ( idx == DEMO_SPHERES ) {
			if ( auto* rp = pipelines.get( "Core_SphereRenderer" ); rp && demoSphereRange.second > 0 ) {
				rp->pushConstants.param0 = ( r.w & 0xFFFFu ) | ( ( r.h & 0xFFFFu ) << 16u );
				rp->pushConstants.param1 = 0u;
				rp->rasterCfg.dispatch = [ rg = demoSphereRange ]( VkCommandBuffer c ) { vkCmdDraw( c, 6, rg.second, 0, rg.first ); };
				invokeScopedGraphics( cmd, rp, r, 0xFFFFFFFFu, frame );
			}
			if ( debugBounds && sphereLineRange.second >= 2 ) {
				if ( auto* lp = pipelines.get( "Core_LineRenderer" ) ) {
					lp->pushConstants.param0 = r.w;
					lp->pushConstants.param1 = r.h;
					lp->rasterCfg.dispatch	 = [ rg = sphereLineRange ]( VkCommandBuffer c ) {
						  vkCmdDraw( c, rg.second, 1, rg.first, 0 );
					};
					invokeScopedGraphics( cmd, lp, r, seed, frame );
				}
			}
			// @demo_end(spheres)
			// @demo_begin(cones)
		} else if ( idx == DEMO_CONES ) {
			if ( auto* bp = pipelines.get( "Core_CapsuleBounds" ); bp && capsules.count > 0 ) {
				bp->pushConstants.param0 = capsules.count;
				bp->computeCfg.dispatch	 = [ n = ( capsules.count + 63u ) / 64u ]( VkCommandBuffer c ) {
					 vkCmdDispatch( c, n, 1, 1 );
				};
				bp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, seed, frame );
			}
			if ( auto* rp = pipelines.get( "Core_CapsuleBox" ); rp && capsules.count > 0 ) {
				rp->pushConstants.param0 = ( r.w & 0xFFFFu ) | ( ( r.h & 0xFFFFu ) << 16u );
				rp->pushConstants.param1 = 0u;
				rp->rasterCfg.dispatch	 = [ n = capsules.count * 36u ]( VkCommandBuffer c ) { vkCmdDraw( c, n, 1, 0, 0 ); };
				invokeScopedGraphics( cmd, rp, r, seed, frame );
			}
			if ( debugBounds && coneLineRange.second >= 2 ) {
				if ( auto* lp = pipelines.get( "Core_LineRenderer" ) ) {
					lp->pushConstants.param0 = r.w;
					lp->pushConstants.param1 = r.h;
					lp->rasterCfg.dispatch	 = [ rg = coneLineRange ]( VkCommandBuffer c ) {
						  vkCmdDraw( c, rg.second, 1, rg.first, 0 );
					};
					invokeScopedGraphics( cmd, lp, r, seed, frame );
				}
			}
			// @demo_end(cones)
			// @demo_begin(bvh)
		} else if ( idx == DEMO_BVH ) {
			if ( auto* bp = pipelines.get( "bvhInset" ); bp && r.w > 16 && r.h > 16 ) {
				vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
				bp->pushConstants.param0 = ( r.x & 0xFFFFu ) | ( ( r.y & 0xFFFFu ) << 16u );
				bp->pushConstants.param1 = ( r.w & 0xFFFFu ) | ( ( r.h & 0xFFFFu ) << 16u );
				bp->computeCfg.dispatch	 = [ w = drawExtent.width, h = drawExtent.height ]( VkCommandBuffer c ) {
					 vkCmdDispatch( c, ( w + 15u ) / 16u, ( h + 15u ) / 16u, 1u );
				};
				bp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, bvh.stats.nodeCount, frame );
			}
			// @demo_end(bvh)
			// @demo_begin(walrus)
		} else if ( idx == DEMO_WALRUS ) {
			if ( auto* bp = pipelines.get( "Core_CapsuleBounds" ); bp && previewCapsules.count > 0 ) {
				bp->descriptors[ 0 ].get = [ this ]() { return resource_t( previewCapsules.paramBuffer.buffer ); };
				bp->descriptors[ 1 ].get = [ this ]() { return resource_t( previewCapsules.transformBuffer.buffer ); };
				bp->pushConstants.param0 = previewCapsules.count;
				bp->computeCfg.dispatch	 = [ n = ( previewCapsules.count + 63u ) / 64u ]( VkCommandBuffer c ) {
					 vkCmdDispatch( c, n, 1, 1 );
				};
				bp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, seed, frame );
				bp->descriptors[ 0 ].get = [ this ]() { return resource_t( capsules.paramBuffer.buffer ); };
				bp->descriptors[ 1 ].get = [ this ]() { return resource_t( capsules.transformBuffer.buffer ); };
			}
			if ( auto* cp = pipelines.get( "Core_CapsuleBox" ); cp && previewCapsules.count > 0 ) {
				cp->descriptors[ 0 ].get = [ this ]() { return resource_t( previewCapsules.paramBuffer.buffer ); };
				cp->descriptors[ 1 ].get = [ this ]() { return resource_t( previewCapsules.transformBuffer.buffer ); };
				cp->pushConstants.param0 = ( r.w & 0xFFFFu ) | ( ( r.h & 0xFFFFu ) << 16u );
				cp->pushConstants.param1 = 0u;
				cp->rasterCfg.dispatch	 = [ n = previewCapsules.count * 36u ]( VkCommandBuffer c ) { vkCmdDraw( c, n, 1, 0, 0 ); };
				invokeScopedGraphics( cmd, cp, r, seed, frame );
				cp->descriptors[ 0 ].get = [ this ]() { return resource_t( capsules.paramBuffer.buffer ); };
				cp->descriptors[ 1 ].get = [ this ]() { return resource_t( capsules.transformBuffer.buffer ); };
			}
			if ( auto* sp = pipelines.get( "Core_SphereRenderer" ); sp && walrusSphereRange.second > 0 ) {
				sp->pushConstants.param0 = ( r.w & 0xFFFFu ) | ( ( r.h & 0xFFFFu ) << 16u );
				sp->pushConstants.param1 = 0u;
				sp->rasterCfg.dispatch	 = [ rg = walrusSphereRange ]( VkCommandBuffer c ) {
					  vkCmdDraw( c, 6, rg.second, 0, rg.first );
				};
				invokeScopedGraphics( cmd, sp, r, walrus.folderTexId, frame );
			}
			// @demo_end(walrus)
		} else if ( ( idx == DEMO_WIN98 || idx == DEMO_PAINT || idx == DEMO_SPLATS ) && !isFullscreen ) {
			const char* thumbKey =
			    ( idx == DEMO_PAINT ) ? "paintMenuThumb" : ( ( idx == DEMO_SPLATS ) ? "splatsMenuThumb" : "win98MenuThumb" );
			if ( auto it = textures.textures.find( thumbKey ); it != textures.textures.end() ) {
				auto& thumb = it->second.image;
				vk::transitionImage( cmd, thumb, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
				vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
				VkImageBlit2 bl{ VK_STRUCTURE_TYPE_IMAGE_BLIT_2 };
				bl.srcOffsets[ 1 ] = { int32_t( thumb.extent.width ), int32_t( thumb.extent.height ), 1 };
				bl.dstOffsets[ 0 ] = { int32_t( r.x + 1 ), int32_t( r.y + 1 ), 0 };
				bl.dstOffsets[ 1 ] = { int32_t( r.x + r.w - 1 ), int32_t( r.y + r.h - 1 ), 1 };
				bl.srcSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
				bl.dstSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
				VkBlitImageInfo2 bi{ VK_STRUCTURE_TYPE_BLIT_IMAGE_INFO_2 };
				bi.srcImage	  = thumb.image;
				bi.srcImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
				bi.dstImage	  = drawImage.image;
				bi.dstImageLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
				bi.filter	  = VK_FILTER_NEAREST;
				bi.regionCount	  = 1;
				bi.pRegions	  = &bl;
				vkCmdBlitImage2( cmd, &bi );
				vk::transitionImage( cmd, thumb, VK_IMAGE_LAYOUT_GENERAL );
				vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
			}
			// @demo_begin(prisms)
		} else if ( idx == DEMO_PRISMS ) {
			if ( auto* pp = pipelines.get( "Core_PrismRenderer" ); pp && prisms.count > 0 ) {
				pp->pushConstants.param0 = ( r.w & 0xFFFFu ) | ( ( r.h & 0xFFFFu ) << 16u );
				pp->pushConstants.param1 = ( r.x & 0xFFFFu ) | ( ( r.y & 0xFFFFu ) << 16u );
				pp->rasterCfg.dispatch	 = [ n = prisms.count * 24u ]( VkCommandBuffer c ) { vkCmdDraw( c, n, 1, 0, 0 ); };
				invokeScopedGraphics( cmd, pp, r, prisms.count, frame );
			}
			if ( debugBounds && prismLineRange.second >= 2 ) {
				if ( auto* lp = pipelines.get( "Core_LineRenderer" ) ) {
					lp->pushConstants.param0 = r.w;
					lp->pushConstants.param1 = r.h;
					lp->rasterCfg.dispatch	 = [ rg = prismLineRange ]( VkCommandBuffer c ) {
						  vkCmdDraw( c, rg.second, 1, rg.first, 0 );
					};
					invokeScopedGraphics( cmd, lp, r, seed, frame );
				}
			}
			if ( auto* sp = pipelines.get( "Core_SphereRenderer" ); sp && prismLightSphereRange.second > 0 ) {
				sp->pushConstants.param0 = ( r.w & 0xFFFFu ) | ( ( r.h & 0xFFFFu ) << 16u );
				sp->pushConstants.param1 = 0u;
				sp->rasterCfg.dispatch	 = [ rg = prismLightSphereRange ]( VkCommandBuffer c ) {
					  vkCmdDraw( c, 6, rg.second, 0, rg.first );
				};
				invokeScopedGraphics( cmd, sp, r, 0xFFFFFFFFu, frame );
			}
		}
		// @demo_end(prisms)
		else if ( idx == DEMO_SPLATS && isFullscreen ) {
			gaussianSplats.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, seed, frame );
		}
	}
	void onRecord( VkCommandBuffer cmd ) override {
		auto* labels = text.getLayer( "demoLabels" );
		auto* header = text.getLayer( "demoHeader" );
		if ( labels ) labels->clear();
		if ( header ) header->clear();
		// Clear global background and depth buffer once per frame
		vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
		vk::syncImage( cmd, pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
		vk::syncImage( cmd, depthImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, true );
		VkClearValue bgClr{};
		bgClr.color = { { 0.032f, 0.024f, 0.056f, 1.0f } };
		VkClearValue pClr{};
		pClr.color.uint32[ 0 ] = 0u;
		VkClearValue dClr{};
		dClr.depthStencil		     = { 0.0f, 0 };
		VkRenderingAttachmentInfo cAtts[ 2 ] = {
		    vk::attachmentInfo( drawImage.imageView[ 0 ], &bgClr ),
		    vk::attachmentInfo( pickImage.imageView[ 0 ], &pClr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ) };
		VkRenderingAttachmentInfo dAtt =
		    vk::attachmentInfo( depthImage.imageView[ 0 ], &dClr, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL );
		VkRenderingInfo ri	= vk::renderingInfo( drawExtent, cAtts, &dAtt );
		ri.colorAttachmentCount = 2;
		vkCmdBeginRendering( cmd, &ri );
		vkCmdEndRendering( cmd );
		if ( walrus.active || drawExtent.width <= 16 || drawExtent.height <= 16 ) {
			if ( auto* hud = text.getLayer( "bvhHud" ) ) hud->visible = false;
			if ( auto* cbg = text.getLayer( "demoCodeBg" ) ) cbg->visible = false;
			if ( auto* cfg = text.getLayer( "demoCodeFg" ) ) cfg->visible = false;
			if ( labels ) labels->visible = false;
			if ( header ) header->visible = false;
			return;
		}
		uint32_t s = genSeed();
		uint32_t f = uint32_t( vkCtx.frameNumber );
		// Render all grid cards except the actively expanding one, then draw the active card on top
		for ( int i = 0; i < TILE_COUNT; ++i ) {
			if ( i == activeTile ) continue;
			tileRect_t r = computeGridTileRect( i, drawExtent );
			if ( i < DEMO_ACTIVE_COUNT ) {
				renderDemoTile( cmd, i, r, s, f, false );
			} else {
				vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
				VkRenderingAttachmentInfo cAtt = vk::attachmentInfo( drawImage.imageView[ 0 ], nullptr );
				VkRenderingInfo rEmpty	       = vk::renderingInfo( drawExtent, &cAtt, nullptr );
				vkCmdBeginRendering( cmd, &rEmpty );
				drawCardFrame( cmd, r, { { 0.040f, 0.032f, 0.068f, 1.0f } }, { { 0.18f, 0.14f, 0.28f, 1.0f } }, false );
				vkCmdEndRendering( cmd );
			}
		}
		if ( activeTile >= 0 && activeTile < DEMO_ACTIVE_COUNT ) {
			tileRect_t r = getTileRect( activeTile, drawExtent );
			renderDemoTile( cmd, activeTile, r, s, f, expandT > 0.98f );
		}
		if ( header ) {
			header->visible = ( expandT < 0.25f );
			if ( header->visible && header->cols > 0 ) {
				tileRect_t topCard = computeGridTileRect( 0, drawExtent );
				int glyphH	   = 16 * int( std::max( 1u, header->scale ) );
				int marginY	   = std::max( 4, ( int( topCard.y ) - glyphH ) / 2 );
				header->offsetPx   = { 0, marginY };
				std::string title  = "Violet Engine Tools Demo";
				uint32_t effCols   = std::max( 1u, header->cols / std::max( 1u, header->scale ) );
				uint32_t col	   = ( effCols > title.size() ) ? ( effCols - uint32_t( title.size() ) ) / 2u : 0u;
				header->writeString( { col, 0u }, title, { 235, 215, 255 } );
			}
		}
		// Render card labels underneath each rectangle when in menu grid view
		if ( labels ) {
			labels->visible = ( expandT < 0.25f );
			if ( labels->visible && labels->cols > 0 && labels->rows > 0 ) {
				float cellW = float( drawExtent.width ) / float( labels->cols );
				float cellH = float( drawExtent.height ) / float( labels->rows );
				for ( int i = 0; i < TILE_COUNT; ++i ) {
					tileRect_t r	     = computeGridTileRect( i, drawExtent );
					std::string_view lbl = TILE_LABELS[ i ];
					uint32_t row	     = std::min( labels->rows - 1u, uint32_t( float( r.y + r.h + 4u ) / cellH ) );
					float centerCol	     = ( float( r.x ) + float( r.w ) * 0.5f ) / cellW;
					int startCol	     = std::max( 0, int( std::round( centerCol - float( lbl.size() ) * 0.5f ) ) );
					glm::ivec3 col	     = ( i >= DEMO_ACTIVE_COUNT )
								   ? glm::ivec3{ 95, 85, 125 }
								   : ( ( i == hoveredTile ) ? glm::ivec3{ 245, 225, 255 } : glm::ivec3{ 185, 165, 225 } );
					labels->writeString( { uint32_t( startCol ), row }, std::string( lbl ), col );
				}
			}
		}
		bool showCodeBox = ( activeTile >= 0 && activeTile < DEMO_ACTIVE_COUNT && expandT > 0.85f && activeTile != DEMO_WALRUS );
		if ( showCodeBox ) {
			std::string tag( TILE_TAGS[ activeTile ] );
			codeInspector.setDemo( activeTile, tag, std::string( TILE_LABELS[ activeTile ] ) );
			codeInspector.update( input, terminal.active, true, tag );
			codeInspector.draw( text, walrusPreview, true, tag );
		} else {
			codeInspector.draw( text, walrusPreview, false, "" );
		}
		// Show TinyBVH stats HUD when the BVH card is expanded
		if ( activeTile == DEMO_BVH && expandT > 0.75f ) {
			tileRect_t r = getTileRect( DEMO_BVH, drawExtent );
			auto& hud    = text.addLayer( "bvhHud", "term" );
			hud.visible  = true;
			hud.offsetPx = { int( r.x + r.w / 2u + 16u ), int( r.y + r.h / 2u + 16u ) };
			if ( ( f % 10u ) == 0u ) {
				hud.clear();
				const auto& st = bvh.stats;
				hud.writeString( { 0u, 0u }, "TINYBVH // GPU ACCEL", { 215, 175, 255 } );
				hud.writeFmt( { 0u, 1u }, { 145, 235, 185 }, "Prims : {}  Nodes : {}", st.primCount, st.nodeCount );
				hud.writeFmt( { 0u, 2u }, { 130, 225, 245 }, "Leaves: {}  Depth : {}", st.leafCount, st.maxDepth );
				hud.writeFmt( { 0u, 3u }, { 255, 195, 115 }, "SAH   : {:.2f}", st.sahCost );
				hud.writeFmt( { 0u, 4u }, { 255, 130, 150 }, "Build : {:.3f} ms", st.buildMs );
				hud.writeString( { 0u, 6u }, "Q1:Depth Q2:ID Q3:Nrm", { 165, 155, 195 } );
				hud.writeString( { 0u, 7u }, "[Esc] Back to Menu", { 220, 190, 255 } );
			}
		} else if ( auto* hud = text.getLayer( "bvhHud" ) ) {
			hud->visible = false;
		}
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
	void onShutdown() override {
		gaussianSplats.shutdown();
		dynaPaint.shutdown();
		previewCapsules.shutdown();
		bvh.shutdown();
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
