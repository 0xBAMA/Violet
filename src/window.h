// =============================================================================
// window.h - SDL3 Window Management Utility
//   - Creates a Vulkan-ready window with custom size or auto-centered 50px margin
//   - Accounts for OS taskbars/docks via primary display usable bounds
//   - Provides instant toggles for fullscreen and borderless window decorators
//   - Exposes clean state queries for minimized status, dimensions, and aspect
//   - Manages SDL_Window lifetime cleanly via init() and destroy()
// =============================================================================
#ifndef WINDOW_H
#define WINDOW_H

#include <SDL3/SDL.h>
#include <glm/glm.hpp>
#include <fmt/core.h>

using glm::ivec2;

struct window_t {
	SDL_Window* handle = nullptr;
	ivec2 size         = ivec2( 0 );
	bool fullscreen    = false;
	bool borderless    = false;

	bool init( const char* title = "Violet", int width = 0, int height = 0, int margin = 50 ) {
		SDL_Rect bounds = { 0, 0, 1280, 720 };
		SDL_GetDisplayUsableBounds( SDL_GetPrimaryDisplay(), &bounds );

		if ( width <= 0 || height <= 0 ) {
			width  = glm::max( bounds.w - margin * 2, 320 );
			height = glm::max( bounds.h - margin * 2, 240 );
		}

		const int posX = bounds.x + ( bounds.w - width ) / 2;
		const int posY = bounds.y + ( bounds.h - height ) / 2;

		SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN;
		handle = SDL_CreateWindow( title, width, height, flags );
		if ( !handle ) {
			fmt::print( stderr, "Window creation failed: {}\n", SDL_GetError() );
			return ( false );
		}

		SDL_SetWindowPosition( handle, posX, posY );
		SDL_ShowWindow( handle );
		size = ivec2( width, height );
		return ( true );
	}

	void setFullscreen( bool enable ) {
		fullscreen = enable;
		if ( handle ) SDL_SetWindowFullscreen( handle, fullscreen );
	}

	void toggleFullscreen() {
		setFullscreen( !fullscreen );
	}

	void setBorderless( bool enable ) {
		borderless = enable;
		if ( handle ) SDL_SetWindowBordered( handle, !borderless );
	}

	void toggleBorderless() {
		setBorderless( !borderless );
	}

	bool isMinimized() const {
		if ( !handle ) return ( true );
		return ( ( SDL_GetWindowFlags( handle ) & SDL_WINDOW_MINIMIZED ) != 0 );
	}

	ivec2 getSize() {
		if ( handle ) SDL_GetWindowSize( handle, &size.x, &size.y );
		return ( size );
	}

	float getAspectRatio() {
		const ivec2 s = getSize();
		return ( s.y > 0 ? float( s.x ) / float( s.y ) : 1.0f );
	}

	void destroy() {
		if ( handle ) {
			SDL_DestroyWindow( handle );
			handle = nullptr;
		}
	}
};

#endif
