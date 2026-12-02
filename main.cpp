#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_vulkan.h>
#include <fmt/core.h>
#include <filesystem>

int main ( int argc, char* argv[] ) {
	namespace fs = std::filesystem;
	fs::current_path ( PROJECT_ROOT_DIR );

	if ( !SDL_Init ( SDL_INIT_VIDEO ) ) {
		fmt::print ( stderr, "SDL_Init failed: :{}\n", SDL_GetError () );
		return 1;
	}

	fmt::print ( "=== Violet Startup Report ===\n" );
	fmt::print ( "  Working Dir  : {}\n", fs::current_path ().string ().c_str () );
	fmt::print ( "  Base Path    : {}\n", SDL_GetBasePath () );
	fmt::print ( "  Platform     : {}\n", SDL_GetPlatform () );
	fmt::print ( "  CPU / RAM    : {} cores | {} MB\n", SDL_GetNumLogicalCPUCores (), SDL_GetSystemRAM () );
	fmt::print ( "  Video Driver : {}\n", SDL_GetCurrentVideoDriver () );
	fmt::print ( "=============================\n" );

	SDL_Window* window = SDL_CreateWindow ( "Violet", 800, 600, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE );
	if ( !window ) {
		fmt::print ( stderr, "Window creation failed: {}\n", SDL_GetError () );
		SDL_Quit ();
		return 1;
	}

	bool running = true;
	SDL_Event event;
	while ( running ) {
		while ( SDL_PollEvent ( &event ) ) {
			if ( event.type == SDL_EVENT_QUIT ) {
				running = false;
			}
		}
	}

	SDL_DestroyWindow ( window );
	SDL_Quit ();
	return 0;
}
