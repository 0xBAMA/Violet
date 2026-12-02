#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <fmt/core.h>
#include <filesystem>
#include "window.h"
#include "inputHandler.h"

static void handleInput( inputHandler_t& input, window_t& window, bool& running ) {
	SDL_Event event;
	while ( SDL_PollEvent( &event ) ) {
		if ( event.type == SDL_EVENT_QUIT ) running = false;
		input.processEvent( event );
	}
	input.update();
	if ( input.getState4( KEY_F11 ) == KEYSTATE_RISING ) window.toggleFullscreen();
	if ( input.shiftHeld() && input.getState4( KEY_ESCAPE ) == KEYSTATE_RISING ) running = false;
}

int main( int argc, char* argv[] ) {
	namespace fs = std::filesystem;
	fs::current_path( PROJECT_ROOT_DIR );

	if ( !SDL_Init( SDL_INIT_VIDEO ) ) {
		fmt::print( stderr, "SDL_Init failed: {}\n", SDL_GetError() );
		return ( 1 );
	}

	window_t window;
	if ( !window.init( "Violet" ) ) {
		SDL_Quit();
		return ( 1 );
	}

	fmt::print( "=== Violet Startup Report ===\n" );
	fmt::print( "  Working Dir  : {}\n", fs::current_path().string() );
	fmt::print( "  Base Path    : {}\n", SDL_GetBasePath() );
	fmt::print( "  Platform     : {}\n", SDL_GetPlatform() );
	fmt::print( "  CPU / RAM    : {} cores | {} MB\n", SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM() );
	fmt::print( "  Video Driver : {}\n", SDL_GetCurrentVideoDriver() );
	fmt::print( "  Window Size  : {} x {}\n", window.size.x, window.size.y );
	fmt::print( "=============================\n" );

	inputHandler_t input;
	input.window = window.handle;

	bool running = true;
	while ( running ) handleInput( input, window, running );

	window.destroy();
	SDL_Quit();
	return ( 0 );
}
