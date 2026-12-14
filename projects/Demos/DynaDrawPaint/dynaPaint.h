#ifndef DYNAPAINT_H
#define DYNAPAINT_H

#include "consoleUI.h"
#include "image.h"
#include "inputHandler.h"
#include "terminal.h"
#include "util/systemCompat.h"
#include "vk/pipelineManager.h"
#include "vk/textureManager.h"
#include "vk/vulkanContext.h"
#include "win98Gui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fmt/format.h>
#include <glm/glm.hpp>
#include <stb_image_write.h>
#include <string>
#include <vector>

struct alignas( 16 ) paintQuad_t {
	glm::vec4 p0p1;	 // xy = p0, zw = p1
	glm::vec4 p2p3;	 // xy = p2, zw = p3
	glm::vec4 color; // rgba
};

struct dynaFilter_t {
	float curx = 0.0f, cury = 0.0f;
	float velx = 0.0f, vely = 0.0f, vel = 0.0f;
	float accx = 0.0f, accy = 0.0f, acc = 0.0f;
	float angx = 0.6f, angy = 0.2f;
	float lastx = 0.0f, lasty = 0.0f;
	float odelx = 0.0f, odely = 0.0f;
	float massScale	 = 1.0f;
	float dragScale	 = 1.0f;
	float widthScale = 1.0f;
	glm::vec2 offset{ 0.0f, 0.0f };
	glm::vec3 tint{ 0.0f, 0.0f, 0.0f };
	bool hasPrev = false;

	void setPos( float x, float y ) {
		curx = lastx = x + offset.x;
		cury = lasty = y + offset.y;
		velx = vely = vel = 0.0f;
		accx = accy = acc = 0.0f;
		odelx = odely = 0.0f;
		hasPrev	      = false;
	}

	bool apply( float mx, float my, float curMass, float curDrag, bool fixedAngle ) {
		if ( !std::isfinite( curx ) || !std::isfinite( cury ) || !std::isfinite( velx ) || !std::isfinite( vely ) ) {
			setPos( mx, my );
			return false;
		}
		float tx   = mx + offset.x;
		float ty   = my + offset.y;
		float m	   = glm::mix( 4.5f, 160.0f, std::clamp( curMass * massScale, 0.0f, 1.0f ) );
		float d	   = std::clamp( curDrag * dragScale, 0.0f, 0.98f );
		float drag = std::max( 0.06f, glm::mix( 0.06f, 0.52f, d * d ) );

		float fx = tx - curx;
		float fy = ty - cury;
		acc	 = std::sqrt( fx * fx + fy * fy );
		if ( acc < 0.0005f ) return false;

		accx = fx / m;
		accy = fy / m;
		velx = ( velx + accx ) * ( 1.0f - drag );
		vely = ( vely + accy ) * ( 1.0f - drag );
		vel  = std::sqrt( velx * velx + vely * vely );
		if ( vel < 0.0005f ) return false;
		if ( vel > 160.0f ) {
			float s = 160.0f / vel;
			velx *= s;
			vely *= s;
			vel = 160.0f;
		}

		if ( fixedAngle ) {
			angx = 0.6f;
			angy = 0.2f;
		} else {
			angx = -vely / vel;
			angy = velx / vel;
		}

		lastx = curx;
		lasty = cury;
		curx  = std::clamp( curx + velx, -256.0f, 1280.0f );
		cury  = std::clamp( cury + vely, -256.0f, 1024.0f );
		return true;
	}
};

struct dynaPaintApp_t {
	static constexpr uint32_t CANVAS_W  = 1024u;
	static constexpr uint32_t CANVAS_H  = 768u;
	static constexpr uint32_t MAX_QUADS = 5000u;
	static constexpr float TIMESLICE    = 0.005f;
	static constexpr int BRISTLE_COLS   = 5;
	static constexpr int BRISTLE_ROWS   = 3;
	static constexpr int BRISTLE_COUNT  = BRISTLE_COLS * BRISTLE_ROWS;

	vulkanContext_t* vkCtx	     = nullptr;
	pipelineManager_t* pipelines = nullptr;
	win98Manager_t* gui	     = nullptr;
	textRenderer_t* text	     = nullptr;

	allocatedImage_t canvasImg{};
	allocatedImage_t baseCanvasImg{};
	allocatedImage_t strokeCovImg{};
	allocatedBuffer_t quadBuffers[ FRAME_OVERLAP ]{};
	uint32_t activeSlot = 0;

	bool open		  = false;
	bool clearRequested	  = true;
	bool strokeStartRequested = false;
	bool saveRequested	  = false;
	int activeTool		  = 1;
	int colorIdx		  = 0;
	glm::vec3 activeInk{ 0.07f, 0.07f, 0.09f };
	bool fixedAngle = true;
	float baseWidth = 18.0f;
	float curMass	= 0.35f;
	float curDrag	= 0.18f;

	float scrollX	   = 0.0f;
	float scrollY	   = 0.0f;
	int dragScrollAxis = 0;
	int dragSlider	   = 0;
	float dragGrabOff  = 0.0f;

	bool drawing   = false;
	float simAccum = 0.0f;
	glm::vec2 prevPx{ 0.0f };
	uint32_t strokePolys = 0;

	dynaFilter_t mainBrush{};
	std::array< dynaFilter_t, BRISTLE_COUNT > bristles{};
	std::vector< paintQuad_t > frameQuads;

	glm::ivec4 canvasFrameRect{ 0 };
	glm::ivec4 canvasViewRect{ 0 };
	glm::ivec4 hScrollRect{ 0 };
	glm::ivec4 vScrollRect{ 0 };
	glm::ivec4 hThumbRect{ 0 };
	glm::ivec4 vThumbRect{ 0 };

	static constexpr std::array< glm::vec3, 8 > PALETTE = { { { 0.07f, 0.07f, 0.09f },
								  { 0.80f, 0.14f, 0.22f },
								  { 0.12f, 0.34f, 0.78f },
								  { 0.11f, 0.52f, 0.28f },
								  { 0.48f, 0.20f, 0.72f },
								  { 0.42f, 0.24f, 0.12f },
								  { 0.86f, 0.56f, 0.12f },
								  { 0.980f, 0.972f, 0.955f } } };

	static constexpr std::array< const char*, 8 > PALETTE_NAMES = { "Sumi Black", "Crimson", "Cobalt", "Pine Green",
									"Violet",     "Sepia",	 "Ochre",  "Eraser" };

	void initBristles() {
		int idx = 0;
		for ( int r = 0; r < BRISTLE_ROWS; ++r ) {
			for ( int c = 0; c < BRISTLE_COLS; ++c ) {
				auto& b	     = bristles[ idx ];
				float u	     = ( float( c ) / float( BRISTLE_COLS - 1 ) ) * 2.0f - 1.0f;
				float v	     = ( float( r ) / float( BRISTLE_ROWS - 1 ) ) * 2.0f - 1.0f;
				uint32_t h   = uint32_t( idx * 747796405u + 2891336453u );
				h	     = ( ( h >> ( ( h >> 28u ) + 4u ) ) ^ h ) * 277803737u;
				float j1     = float( ( h >> 8u ) & 0xFFu ) / 255.0f - 0.5f;
				float j2     = float( ( h >> 16u ) & 0xFFu ) / 255.0f - 0.5f;
				float j3     = float( ( h >> 24u ) & 0xFFu ) / 255.0f - 0.5f;
				b.offset     = glm::vec2( u * 14.0f + j1 * 2.4f, v * 7.0f + j2 * 1.8f );
				b.massScale  = 1.0f + j1 * 0.34f;
				b.dragScale  = 1.0f + j2 * 0.28f;
				b.widthScale = 0.24f + j3 * 0.06f;
				b.tint	     = glm::vec3( 0.0f );
				idx++;
			}
		}
	}

	void buildMenuThumbnail( textureManager_t& textures ) {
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
		color4u_t face{ { 192, 192, 192, 255 } }, navy{ { 0, 0, 132, 255 } }, white{ { 255, 255, 255, 255 } },
		    paper{ { 250, 248, 244, 255 } }, ink{ { 22, 20, 30, 255 } };
		bevel( 26, 14, 348, 197, face );
		fill( 29, 17, 342, 13, navy );
		drawMiniStr( 33, 20, "Violet // DynaDraw Paint", white );
		bevel( 359, 19, 10, 9, face );
		bevel( 30, 33, 44, 13, face );
		drawMiniStr( 36, 36, "Clear", ink );
		bevel( 77, 33, 52, 13, face );
		drawMiniStr( 83, 36, "Save PNG", ink );
		bevel( 30, 49, 54, 156, face );
		bevel( 34, 54, 46, 14, face );
		drawMiniStr( 38, 57, "Pixel", ink );
		bevel( 34, 71, 46, 14, face, true );
		drawMiniStr( 38, 74, "DynaDraw", ink );
		bevel( 34, 88, 46, 14, face );
		drawMiniStr( 38, 91, "Bristle", ink );
		bevel( 88, 49, 282, 156, paper, true );
		for ( int i = 0; i < 160; ++i ) {
			float t = float( i ) / 159.0f * 6.2831853f;
			int cx	= 228 + int( std::sin( t ) * 86.0f * std::cos( t * 0.5f ) );
			int cy	= 126 + int( std::sin( t * 2.0f ) * 38.0f );
			int rad = std::max( 1, int( 4.5f * ( 0.4f + 0.6f * std::abs( std::cos( t ) ) ) ) );
			fill( cx - rad, cy - rad / 2, rad * 2, std::max( 2, rad ), ink );
		}
		textures.uploadRGBA8( "paintMenuThumb", img );
	}
	void init( vulkanContext_t* ctx, pipelineManager_t* pm, win98Manager_t* gm, textRenderer_t* tr, textureManager_t& textures ) {
		vkCtx	  = ctx;
		pipelines = pm;
		gui	  = gm;
		text	  = tr;
		initBristles();
		buildMenuThumbnail( textures );

		canvasImg = vkCtx->createImage( { CANVAS_W, CANVAS_H, 1 }, VK_FORMAT_R8G8B8A8_UNORM,
						VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
						"DynaPaintCanvas" );
		baseCanvasImg =
		    vkCtx->createImage( { CANVAS_W, CANVAS_H, 1 }, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT, "DynaPaintBaseCanvas" );
		strokeCovImg =
		    vkCtx->createImage( { CANVAS_W, CANVAS_H, 1 }, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT, "DynaPaintStrokeCov" );
		vkCtx->immediateSubmit( [ & ]( VkCommandBuffer cmd ) {
			vk::transitionImage( cmd, canvasImg, VK_IMAGE_LAYOUT_GENERAL );
			vk::transitionImage( cmd, baseCanvasImg, VK_IMAGE_LAYOUT_GENERAL );
			vk::transitionImage( cmd, strokeCovImg, VK_IMAGE_LAYOUT_GENERAL );
		} );

		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s ) {
			quadBuffers[ s ] = vkCtx->createBuffer( size_t( MAX_QUADS ) * sizeof( paintQuad_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
								VMA_MEMORY_USAGE_CPU_TO_GPU, "DynaPaintQuads" );
		}

		computeConfig_t cfg{};
		cfg.name	= "Demo_PaintStroke";
		cfg.shaderPath	= PROJECT_ROOT_DIR "/projects/Demos/DynaDrawPaint/shaders/paintStroke.comp";
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &canvasImg ); } },
				    { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &baseCanvasImg ); } },
				    { 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &strokeCovImg ); } },
				    { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, sizeof( paintQuad_t ), 0,
				      [ this ]() { return resource_t( quadBuffers[ activeSlot ].buffer ); } } };
		pipelines->add( cfg );

		win98Window_t pw{};
		pw.id		 = "dynaPaintWin";
		pw.title	 = "Violet // DynaDraw Paint (1024x768)";
		pw.x		 = 32;
		pw.y		 = 28;
		pw.w             = 1300;
		pw.h             = 900;
		pw.minW		 = 520;
		pw.minH		 = 380;
		pw.visible	 = false;
		pw.closeable	 = false;
		pw.resizable	 = true;
		pw.dragTitleOnly = true;
		pw.customDraw	 = [ this ]( win98Manager_t&, textLayer_t* lyr ) { drawWindowContent( lyr ); };
		gui->addWindow( std::move( pw ) );
	}

	void setOpen( bool isOpen ) {
		open = isOpen;
		if ( auto* w = gui->getWindow( "dynaPaintWin" ) ) w->visible = isOpen;
		if ( !isOpen ) {
			drawing	       = false;
			dragScrollAxis = 0;
			dragSlider     = 0;
		}
	}

	void emitRibbonSegment( dynaFilter_t& f, float widthMul, glm::vec3 baseCol, float alpha = 1.0f ) {
		if ( frameQuads.size() >= MAX_QUADS || strokePolys >= MAX_QUADS ) return;
		float velNorm = f.vel / float( CANVAS_W );
		float wid     = std::max( 0.0015f, 0.040f - velNorm ) * ( baseWidth * 24.0f ) * widthMul;
		wid	      = std::clamp( wid, 1.45f, baseWidth * widthMul * 1.35f );
		float delx    = f.angx * wid;
		float dely    = f.angy * wid;
		if ( !f.hasPrev ) {
			f.odelx	  = delx;
			f.odely	  = dely;
			f.hasPrev = true;
		} else if ( f.odelx * delx + f.odely * dely < 0.0f ) {
			delx = -delx;
			dely = -dely;
		}
		glm::vec2 p0( f.lastx + f.odelx, f.lasty + f.odely );
		glm::vec2 p1( f.lastx - f.odelx, f.lasty - f.odely );
		glm::vec2 p2( f.curx - delx, f.cury - dely );
		glm::vec2 p3( f.curx + delx, f.cury + dely );
		glm::vec3 col = glm::clamp( baseCol + f.tint, 0.0f, 1.0f );
		frameQuads.push_back( { glm::vec4( p0, p1 ), glm::vec4( p2, p3 ), glm::vec4( col, alpha ) } );
		f.odelx = delx;
		f.odely = dely;
		strokePolys++;
	}

	void emitPixelSegment( glm::vec2 a, glm::vec2 b, float radius, glm::vec3 col ) {
		float dist = glm::length( b - a );
		int steps  = std::max( 1, int( std::ceil( dist / std::max( 1.0f, radius * 0.45f ) ) ) );
		for ( int s = 0; s <= steps && frameQuads.size() < MAX_QUADS; ++s ) {
			float t	    = ( steps > 0 ) ? ( float( s ) / float( steps ) ) : 0.0f;
			glm::vec2 c = glm::mix( a, b, t );
			glm::vec2 p0( c.x - radius, c.y - radius );
			glm::vec2 p1( c.x + radius, c.y - radius );
			glm::vec2 p2( c.x + radius, c.y + radius );
			glm::vec2 p3( c.x - radius, c.y + radius );
			frameQuads.push_back( { glm::vec4( p0, p1 ), glm::vec4( p2, p3 ), glm::vec4( col, 1.0f ) } );
		}
	}
	void updateAndLayout( float dt, const inputHandler_t& input, bool consoleOpen, bool blockInput, VkExtent2D ext ) {
		auto* w	  = gui->getWindow( "dynaPaintWin" );
		auto* lyr = text ? text->getLayer( "win98_dynaPaintWin" ) : nullptr;
		if ( !w || !open || consoleOpen ) {
			if ( w ) w->visible = false;
			if ( lyr ) lyr->visible = false;
			drawing	       = false;
			dragScrollAxis = 0;
			dragSlider     = 0;
			return;
		}
		w->visible = true;
		if ( lyr ) lyr->visible = true;

		if ( ext.width > 0 && ext.height > 0 ) {
w->x = std::clamp( w->x, 0, std::max( 0, int( ext.width ) - w->minW ) );
w->y = std::clamp( w->y, 0, std::max( 0, int( ext.height ) - w->minH ) );
w->w = std::clamp( w->w, std::min( w->minW, int( ext.width ) ), std::max( 64, int( ext.width ) - w->x ) );
w->h = std::clamp( w->h, std::min( w->minH, int( ext.height ) ), std::max( 64, int( ext.height ) - w->y ) );
}

		constexpr int TOP_H    = 32;
		constexpr int SIDE_W   = 116;
		constexpr int SB_THICK = 16;

		const int topBarY  = w->y + 32;
		const int sidebarX = w->x + 8;
		const int bodyY	   = topBarY + TOP_H + 4;
		const int bodyH	   = std::max( 80, ( w->y + w->h - 8 ) - bodyY );
		const int frameX   = sidebarX + SIDE_W + 6;
		const int frameW   = std::max( 80, ( w->x + w->w - 8 ) - frameX );
		canvasFrameRect	   = { frameX, bodyY, frameW, bodyH };

		const int innerX = frameX + 2;
		const int innerY = bodyY + 2;
		const int innerW = std::max( 32, frameW - 4 );
		const int innerH = std::max( 32, bodyH - 4 );

		bool needH = ( innerW < int( CANVAS_W ) );
		bool needV = ( innerH < int( CANVAS_H ) );
		if ( needH && ( innerH - SB_THICK ) < int( CANVAS_H ) ) needV = true;
		if ( needV && ( innerW - SB_THICK ) < int( CANVAS_W ) ) needH = true;

		int availW     = std::max( 32, innerW - ( needV ? SB_THICK : 0 ) );
		int availH     = std::max( 32, innerH - ( needH ? SB_THICK : 0 ) );
		int viewW      = std::min< int >( CANVAS_W, availW );
		int viewH      = std::min< int >( CANVAS_H, availH );
		canvasViewRect = { innerX, innerY, viewW, viewH };

		float maxScrollX = float( std::max( 0, int( CANVAS_W ) - viewW ) );
		float maxScrollY = float( std::max( 0, int( CANVAS_H ) - viewH ) );
		scrollX		 = std::clamp( scrollX, 0.0f, maxScrollX );
		scrollY		 = std::clamp( scrollY, 0.0f, maxScrollY );

		hScrollRect = needH ? glm::ivec4{ innerX, innerY + availH, availW, SB_THICK } : glm::ivec4{ 0 };
		vScrollRect = needV ? glm::ivec4{ innerX + availW, innerY, SB_THICK, availH } : glm::ivec4{ 0 };
		hThumbRect  = glm::ivec4{ 0 };
		vThumbRect  = glm::ivec4{ 0 };

		if ( needH ) {
			int thumbW = std::max( 24, int( float( availW ) * ( float( viewW ) / float( CANVAS_W ) ) ) );
			int trackW = std::max( 1, availW - thumbW );
			int tx	   = innerX + ( maxScrollX > 0.0f ? int( ( scrollX / maxScrollX ) * float( trackW ) ) : 0 );
			hThumbRect = { tx, innerY + availH, thumbW, SB_THICK };
		}
		if ( needV ) {
			int thumbH = std::max( 24, int( float( availH ) * ( float( viewH ) / float( CANVAS_H ) ) ) );
			int trackH = std::max( 1, availH - thumbH );
			int ty	   = innerY + ( maxScrollY > 0.0f ? int( ( scrollY / maxScrollY ) * float( trackH ) ) : 0 );
			vThumbRect = { innerX + availW, ty, SB_THICK, thumbH };
		}

		ivec2 mp   = input.getMousePos();
		int lmb	   = input.getState4( MOUSE_BUTTON_LEFT );
		auto inBox = [ & ]( glm::ivec4 b ) {
			return b.z > 0 && b.w > 0 && mp.x >= b.x && mp.x < b.x + b.z && mp.y >= b.y && mp.y < b.y + b.w;
		};

		if ( lmb == KEYSTATE_FALLING || lmb == KEYSTATE_OFF ) {
			drawing	       = false;
			dragScrollAxis = 0;
			dragSlider     = 0;
		}
		if ( dragSlider == 1 && lmb == KEYSTATE_ON ) {
			curMass = std::clamp( float( mp.x - ( sidebarX + 8 ) ) / float( SIDE_W - 16 ), 0.02f, 1.0f );
			return;
		}
		if ( dragSlider == 2 && lmb == KEYSTATE_ON ) {
			curDrag = std::clamp( float( mp.x - ( sidebarX + 8 ) ) / float( SIDE_W - 16 ), 0.0f, 1.0f );
			return;
		}
		if ( dragScrollAxis == 1 && lmb == KEYSTATE_ON && needH ) {
			int trackW = std::max( 1, availW - hThumbRect.z );
			scrollX	   = std::clamp( float( mp.x - innerX - dragGrabOff ) / float( trackW ), 0.0f, 1.0f ) * maxScrollX;
			return;
		}
		if ( dragScrollAxis == 2 && lmb == KEYSTATE_ON && needV ) {
			int trackH = std::max( 1, availH - vThumbRect.w );
			scrollY	   = std::clamp( float( mp.y - innerY - dragGrabOff ) / float( trackH ), 0.0f, 1.0f ) * maxScrollY;
			return;
		}
		if ( !blockInput && inBox( canvasFrameRect ) ) {
			vec2 wh = input.getMouseWheel();
			if ( wh.y != 0.0f || wh.x != 0.0f ) {
				if ( input.shiftHeld() )
					scrollX = std::clamp( scrollX - ( wh.x != 0.0f ? wh.x : wh.y ) * 40.0f, 0.0f, maxScrollX );
				else
					scrollY = std::clamp( scrollY - wh.y * 40.0f, 0.0f, maxScrollY );
			}
		}

		if ( lmb == KEYSTATE_RISING && !blockInput ) {
			if ( inBox( { w->x + 8, topBarY + 2, 64, 26 } ) ) {
				clearRequested = true;
				return;
			}
			if ( inBox( { w->x + 76, topBarY + 2, 88, 26 } ) ) {
				saveRequested = true;
				return;
			}
			if ( inBox( { w->x + 168, topBarY + 2, 108, 26 } ) ) {
				fixedAngle = !fixedAngle;
				return;
			}
			if ( inBox( { w->x + 280, topBarY + 2, 28, 26 } ) ) {
				baseWidth = std::max( 2.0f, baseWidth / 1.35f );
				return;
			}
			if ( inBox( { w->x + 312, topBarY + 2, 28, 26 } ) ) {
				baseWidth = std::min( 64.0f, baseWidth * 1.35f );
				return;
			}
			for ( int ci = 0; ci < 8; ++ci ) {
				glm::ivec4 sw{ w->x + 348 + ci * 22, topBarY + 3, 20, 24 };
				if ( sw.x + sw.z < w->x + w->w - 8 && inBox( sw ) ) {
					colorIdx = ci;
					return;
				}
			}
			for ( int ti = 0; ti < 3; ++ti ) {
				if ( inBox( { sidebarX + 6, bodyY + 8 + ti * 32, SIDE_W - 12, 28 } ) ) {
					activeTool = ti;
					return;
				}
			}
			glm::ivec4 massBar{ sidebarX + 8, bodyY + 132, SIDE_W - 16, 18 };
			glm::ivec4 dragBar{ sidebarX + 8, bodyY + 174, SIDE_W - 16, 18 };
			if ( inBox( massBar ) ) {
				dragSlider = 1;
				curMass	   = std::clamp( float( mp.x - massBar.x ) / float( massBar.z ), 0.02f, 1.0f );
				return;
			}
			if ( inBox( dragBar ) ) {
				dragSlider = 2;
				curDrag	   = std::clamp( float( mp.x - dragBar.x ) / float( dragBar.z ), 0.0f, 1.0f );
				return;
			}
			if ( needH && inBox( hScrollRect ) ) {
				if ( inBox( hThumbRect ) ) {
					dragScrollAxis = 1;
					dragGrabOff    = float( mp.x - hThumbRect.x );
				} else
					scrollX =
					    std::clamp( float( mp.x - innerX - hThumbRect.z / 2 ) / float( std::max( 1, availW - hThumbRect.z ) ),
							0.0f, 1.0f ) *
					    maxScrollX;
				return;
			}
			if ( needV && inBox( vScrollRect ) ) {
				if ( inBox( vThumbRect ) ) {
					dragScrollAxis = 2;
					dragGrabOff    = float( mp.y - vThumbRect.y );
				} else
					scrollY =
					    std::clamp( float( mp.y - innerY - vThumbRect.w / 2 ) / float( std::max( 1, availH - vThumbRect.w ) ),
							0.0f, 1.0f ) *
					    maxScrollY;
				return;
			}
			if ( inBox( canvasViewRect ) ) {
				drawing		     = true;
				strokeStartRequested = true;
				simAccum	     = 0.0f;
				strokePolys	     = 0;
				glm::vec2 cPos( float( mp.x - innerX ) + scrollX, float( mp.y - innerY ) + scrollY );
				prevPx = cPos;
				mainBrush.setPos( cPos.x, cPos.y );
				for ( auto& b : bristles )
					b.setPos( cPos.x, cPos.y );
				if ( activeTool == 0 ) emitPixelSegment( cPos, cPos, std::max( 1.0f, baseWidth * 0.25f ), PALETTE[ colorIdx ] );
			}
		}

		activeInk = glm::mix( activeInk, PALETTE[ colorIdx ], 1.0f - std::exp( -std::min( dt, 0.05f ) * 14.0f ) );

		if ( drawing && lmb == KEYSTATE_ON ) {
			glm::vec2 cPos( std::clamp( float( mp.x - innerX ) + scrollX, 0.0f, float( CANVAS_W - 1 ) ),
					std::clamp( float( mp.y - innerY ) + scrollY, 0.0f, float( CANVAS_H - 1 ) ) );
			glm::vec3 col = PALETTE[ colorIdx ];
			if ( activeTool == 0 ) {
				emitPixelSegment( prevPx, cPos, std::max( 1.0f, baseWidth * 0.25f ), col );
				prevPx = cPos;
			} else {
				simAccum += std::min( dt, 0.05f );
				int totalSteps = std::min( 24, int( simAccum / TIMESLICE ) );
				if ( totalSteps > 0 ) {
					simAccum -= float( totalSteps ) * TIMESLICE;
					for ( int s = 1; s <= totalSteps; ++s ) {
						float u	      = float( s ) / float( totalSteps );
						glm::vec2 sub = glm::mix( prevPx, cPos, u );
						if ( activeTool == 1 ) {
							if ( mainBrush.apply( sub.x, sub.y, curMass, curDrag, fixedAngle ) )
								emitRibbonSegment( mainBrush, 1.0f, col, 1.0f );
						} else if ( activeTool == 2 ) {
							for ( int bi = 0; bi < BRISTLE_COUNT; ++bi ) {
								auto& b = bristles[ bi ];
								if ( b.apply( sub.x, sub.y, curMass, curDrag, fixedAngle ) ) {
									float wave =
									    0.028f * std::sin( float( strokePolys ) * 0.04f + float( bi ) * 0.7f );
									emitRibbonSegment( b, b.widthScale,
											   col + glm::vec3( wave, -wave * 0.5f, wave * 0.7f ), 1.0f );
								}
							}
						}
					}
					prevPx = cPos;
				}
			}
		}
	}
	void drawWindowContent( textLayer_t* lyr ) {
		auto* w = gui->getWindow( "dynaPaintWin" );
		if ( !w || !open ) return;
		constexpr int TOP_H    = 32;
		constexpr int SIDE_W   = 116;
		constexpr int SB_THICK = 16;

		const int topBarY  = w->y + 32;
		const int sidebarX = w->x + 8;
		const int bodyY	   = topBarY + TOP_H + 4;
		const int bodyH	   = std::max( 80, ( w->y + w->h - 8 ) - bodyY );
		const int innerX   = canvasFrameRect.x + 2;
		const int innerY   = canvasFrameRect.y + 2;
		const int availW   = std::max( 32, ( canvasFrameRect.z - 4 ) - ( vScrollRect.w > 0 ? SB_THICK : 0 ) );
		const int availH   = std::max( 32, ( canvasFrameRect.w - 4 ) - ( hScrollRect.z > 0 ? SB_THICK : 0 ) );
		bool needH	   = ( hScrollRect.z > 0 );
		bool needV	   = ( vScrollRect.w > 0 );

		const glm::vec4 face{ 0.753f, 0.753f, 0.753f, 1.0f }, white{ 1.0f }, dk{ 0.50f, 0.50f, 0.52f, 1.0f },
		    wellBg{ 0.36f, 0.36f, 0.38f, 1.0f }, navy{ 0.0f, 0.0f, 0.50f, 1.0f };
		constexpr int GW = 8, GH = 16;

		gui->pushQuad( float( w->x + 8 ), float( topBarY + 2 ), 64.0f, 26.0f, face, 1u, w->basePickId + 20u );
		gui->pushQuad( float( w->x + 76 ), float( topBarY + 2 ), 88.0f, 26.0f, face, 1u, w->basePickId + 21u );
		gui->pushQuad( float( w->x + 168 ), float( topBarY + 2 ), 108.0f, 26.0f, face, fixedAngle ? 2u : 1u, w->basePickId + 22u );
		gui->pushQuad( float( w->x + 280 ), float( topBarY + 2 ), 28.0f, 26.0f, face, 1u, w->basePickId + 23u );
		gui->pushQuad( float( w->x + 312 ), float( topBarY + 2 ), 28.0f, 26.0f, face, 1u, w->basePickId + 24u );

		for ( int ci = 0; ci < 8; ++ci ) {
			int sx = w->x + 348 + ci * 22;
			if ( sx + 20 >= w->x + w->w - 8 ) break;
			gui->pushQuad( float( sx ), float( topBarY + 3 ), 20.0f, 24.0f, glm::vec4( PALETTE[ ci ], 1.0f ),
				       ( ci == colorIdx ) ? 2u : 1u, w->basePickId + 30u + uint32_t( ci ) );
		}

		gui->pushQuad( float( sidebarX ), float( bodyY ), float( SIDE_W ), float( bodyH ), face, 2u, w->basePickId );
		for ( int ti = 0; ti < 3; ++ti ) {
			bool sel = ( activeTool == ti );
			gui->pushQuad( float( sidebarX + 6 ), float( bodyY + 8 + ti * 32 ), float( SIDE_W - 12 ), 28.0f, sel ? white : face,
				       sel ? 2u : 1u, w->basePickId + 40u + uint32_t( ti ) );
		}
		gui->pushQuad( float( sidebarX + 8 ), float( bodyY + 132 ), float( SIDE_W - 16 ), 16.0f, white, 2u, w->basePickId + 45u );
		gui->pushQuad( float( sidebarX + 10 ), float( bodyY + 134 ), float( SIDE_W - 20 ) * curMass, 12.0f, navy, 0u, w->basePickId + 45u );
		gui->pushQuad( float( sidebarX + 8 ), float( bodyY + 174 ), float( SIDE_W - 16 ), 16.0f, white, 2u, w->basePickId + 46u );
		gui->pushQuad( float( sidebarX + 10 ), float( bodyY + 176 ), float( SIDE_W - 20 ) * curDrag, 12.0f, navy, 0u, w->basePickId + 46u );
		gui->pushQuad( float( sidebarX + 8 ), float( bodyY + 220 ), 24.0f, 22.0f, glm::vec4( PALETTE[ colorIdx ], 1.0f ), 2u, w->basePickId );

		gui->pushQuad( float( canvasFrameRect.x ), float( canvasFrameRect.y ), float( canvasFrameRect.z ), float( canvasFrameRect.w ), wellBg,
			       2u, w->basePickId );
		if ( needH ) {
			gui->pushQuad( float( hScrollRect.x ), float( hScrollRect.y ), float( hScrollRect.z ), float( hScrollRect.w ), dk, 2u,
				       w->basePickId + 50u );
			gui->pushQuad( float( hThumbRect.x ), float( hThumbRect.y ), float( hThumbRect.z ), float( hThumbRect.w ), face, 1u,
				       w->basePickId + 51u );
		}
		if ( needV ) {
			gui->pushQuad( float( vScrollRect.x ), float( vScrollRect.y ), float( vScrollRect.z ), float( vScrollRect.w ), dk, 2u,
				       w->basePickId + 52u );
			gui->pushQuad( float( vThumbRect.x ), float( vThumbRect.y ), float( vThumbRect.z ), float( vThumbRect.w ), face, 1u,
				       w->basePickId + 53u );
		}
		if ( needH && needV ) {
			gui->pushQuad( float( innerX + availW ), float( innerY + availH ), float( SB_THICK ), float( SB_THICK ), face, 1u,
				       w->basePickId );
		}

		if ( lyr ) {
			lyr->offsetPx	= { w->x + 8, w->y + 8 };
			lyr->clipRectPx = { w->x + 2, w->y + 2, w->x + w->w - 2, w->y + w->h - 2 };
			auto putGrid	= [ & ]( int px, int py, const std::string& s, glm::ivec3 c ) {
				   int col = std::max( 0, int( std::round( float( px - ( w->x + 8 ) ) / float( GW ) ) ) );
				   int row = std::max( 0, int( std::round( float( py - ( w->y + 8 ) ) / float( GH ) ) ) );
				   lyr->writeString( { uint32_t( col ), uint32_t( row ) }, s, c );
			};
			putGrid( w->x + 20, topBarY + 7, "Clear", { 12, 12, 12 } );
			putGrid( w->x + 88, topBarY + 7, "Save PNG", { 12, 12, 12 } );
			putGrid( w->x + 178, topBarY + 7, fixedAngle ? "Angle:Fixed" : "Angle:Vel", { 12, 12, 12 } );
			putGrid( w->x + 290, topBarY + 7, "-", { 12, 12, 12 } );
			putGrid( w->x + 322, topBarY + 7, "+", { 12, 12, 12 } );

			const char* toolLabels[ 3 ] = { "Pixel", "DynaDraw", "Bristle" };
			for ( int ti = 0; ti < 3; ++ti ) {
				putGrid( sidebarX + 16, bodyY + 14 + ti * 32, toolLabels[ ti ], { 12, 12, 12 } );
			}
			putGrid( sidebarX + 8, bodyY + 112, fmt::format( "Mass: {:.2f}", curMass ), { 16, 16, 16 } );
			putGrid( sidebarX + 8, bodyY + 154, fmt::format( "Drag: {:.2f}", curDrag ), { 16, 16, 16 } );
			putGrid( sidebarX + 8, bodyY + 198, fmt::format( "Width: {:.0f}px", baseWidth ), { 16, 16, 16 } );
			putGrid( sidebarX + 38, bodyY + 223, PALETTE_NAMES[ colorIdx ], { 16, 16, 16 } );
			putGrid( sidebarX + 8, bodyY + 250, fmt::format( "Polys: {}", strokePolys ), { 55, 45, 85 } );
		}
	}

	void recordCanvasPasses( VkCommandBuffer cmd, descriptorAllocator_t& alloc, allocatedImage_t& drawImage, uint32_t seed, uint32_t frame ) {
		if ( !open ) return;
		activeSlot = uint32_t( frame % FRAME_OVERLAP );
		auto* pipe = pipelines->get( "Demo_PaintStroke" );
		if ( pipe ) {
			if ( clearRequested ) {
				vk::syncImage( cmd, canvasImg, VK_IMAGE_LAYOUT_GENERAL );
				pipe->pushConstants.param0 = 0u;
				pipe->pushConstants.param1 = 0u;
				pipe->computeCfg.dispatch  = []( VkCommandBuffer c ) {
					 vkCmdDispatch( c, ( CANVAS_W + 15u ) / 16u, ( CANVAS_H + 15u ) / 16u, 1u );
				};
				pipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
				clearRequested = false;
				strokePolys    = 0;
			}
			if ( strokeStartRequested ) {
				vk::syncImage( cmd, canvasImg, VK_IMAGE_LAYOUT_GENERAL );
				vk::syncImage( cmd, baseCanvasImg, VK_IMAGE_LAYOUT_GENERAL );
				vk::syncImage( cmd, strokeCovImg, VK_IMAGE_LAYOUT_GENERAL );
				pipe->pushConstants.param0 = 1u;
				pipe->pushConstants.param1 = 0u;
				pipe->computeCfg.dispatch  = []( VkCommandBuffer c ) {
					 vkCmdDispatch( c, ( CANVAS_W + 15u ) / 16u, ( CANVAS_H + 15u ) / 16u, 1u );
				};
				pipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
				strokeStartRequested = false;
			}
			if ( !frameQuads.empty() ) {
				uint32_t qCount = uint32_t( std::min< size_t >( frameQuads.size(), MAX_QUADS ) );
				std::memcpy( quadBuffers[ activeSlot ].info.pMappedData, frameQuads.data(),
					     size_t( qCount ) * sizeof( paintQuad_t ) );
				if ( pipe->descriptors.size() >= 4 ) pipe->descriptors[ 3 ].size = size_t( qCount ) * sizeof( paintQuad_t );
				vk::syncImage( cmd, canvasImg, VK_IMAGE_LAYOUT_GENERAL );
				vk::syncImage( cmd, baseCanvasImg, VK_IMAGE_LAYOUT_GENERAL );
				vk::syncImage( cmd, strokeCovImg, VK_IMAGE_LAYOUT_GENERAL );
				pipe->pushConstants.param0 = 2u;
				pipe->pushConstants.param1 = qCount;
				pipe->computeCfg.dispatch  = []( VkCommandBuffer c ) {
					 vkCmdDispatch( c, ( CANVAS_W + 15u ) / 16u, ( CANVAS_H + 15u ) / 16u, 1u );
				};
				pipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
				frameQuads.clear();
			}
		}

		int dstX0 = std::max( 0, canvasViewRect.x );
		int dstY0 = std::max( 0, canvasViewRect.y );
		int maxW  = std::min< int >( canvasViewRect.z, int( drawImage.extent.width ) - dstX0 );
		int maxH  = std::min< int >( canvasViewRect.w, int( drawImage.extent.height ) - dstY0 );
		if ( maxW > 2 && maxH > 2 ) {
			vk::transitionImage( cmd, canvasImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
			int sx0 = std::clamp( int( std::round( scrollX ) ), 0, int( CANVAS_W ) - 1 );
			int sy0 = std::clamp( int( std::round( scrollY ) ), 0, int( CANVAS_H ) - 1 );
			int sx1 = std::min< int >( CANVAS_W, sx0 + maxW );
			int sy1 = std::min< int >( CANVAS_H, sy0 + maxH );
			int bw	= sx1 - sx0;
			int bh	= sy1 - sy0;
			VkImageBlit2 bl{ VK_STRUCTURE_TYPE_IMAGE_BLIT_2 };
			bl.srcOffsets[ 0 ] = { sx0, sy0, 0 };
			bl.srcOffsets[ 1 ] = { sx1, sy1, 1 };
			bl.dstOffsets[ 0 ] = { dstX0, dstY0, 0 };
			bl.dstOffsets[ 1 ] = { dstX0 + bw, dstY0 + bh, 1 };
			bl.srcSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
			bl.dstSubresource  = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
			VkBlitImageInfo2 bi{ VK_STRUCTURE_TYPE_BLIT_IMAGE_INFO_2 };
			bi.srcImage	  = canvasImg.image;
			bi.srcImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
			bi.dstImage	  = drawImage.image;
			bi.dstImageLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			bi.filter	  = VK_FILTER_NEAREST;
			bi.regionCount	  = 1;
			bi.pRegions	  = &bl;
			vkCmdBlitImage2( cmd, &bi );
			vk::transitionImage( cmd, canvasImg, VK_IMAGE_LAYOUT_GENERAL );
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		}
	}

	void handleSaveIfPending() {
		if ( !saveRequested ) return;
		saveRequested	      = false;
		VkDeviceSize bytes    = VkDeviceSize( CANVAS_W ) * CANVAS_H * 4;
		allocatedBuffer_t stg = vkCtx->createBuffer( bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU );
		vkCtx->immediateSubmit( [ & ]( VkCommandBuffer cmd ) {
			vk::transitionImage( cmd, canvasImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL );
			VkBufferImageCopy reg{};
			reg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
			reg.imageExtent	     = { CANVAS_W, CANVAS_H, 1 };
			vkCmdCopyImageToBuffer( cmd, canvasImg.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stg.buffer, 1, &reg );
			vk::transitionImage( cmd, canvasImg, VK_IMAGE_LAYOUT_GENERAL );
		} );
		std::filesystem::path dir = std::filesystem::path( PROJECT_ROOT_DIR ) / "captures";
		std::error_code ec;
		std::filesystem::create_directories( dir, ec );
		std::time_t now = std::time( nullptr );
		std::tm tm	= agnosticLocaltime( now );
		char buf[ 64 ];
		std::strftime( buf, sizeof( buf ), "dynadraw_%Y%m%d_%H%M%S.png", &tm );
		std::string outPath = ( dir / buf ).generic_string();
		if ( stg.info.pMappedData &&
		     stbi_write_png( outPath.c_str(), int( CANVAS_W ), int( CANVAS_H ), 4, stg.info.pMappedData, int( CANVAS_W * 4 ) ) ) {
			VIOLET_LOG( "Saved DynaDraw canvas: {}", outPath );
		}
		vkCtx->destroyBuffer( stg );
	}

	void shutdown() {
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s ) {
			if ( vkCtx && quadBuffers[ s ].buffer ) {
				vkCtx->destroyBuffer( quadBuffers[ s ] );
				quadBuffers[ s ] = {};
			}
		}
		if ( vkCtx && strokeCovImg.image ) {
			vkCtx->destroyImage( strokeCovImg );
			strokeCovImg = {};
		}
		if ( vkCtx && baseCanvasImg.image ) {
			vkCtx->destroyImage( baseCanvasImg );
			baseCanvasImg = {};
		}
		if ( vkCtx && canvasImg.image ) {
			vkCtx->destroyImage( canvasImg );
			canvasImg = {};
		}
	}
};
#endif
