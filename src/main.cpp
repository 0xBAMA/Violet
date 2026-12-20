#include "engine.h"
#include "projectRegistry.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stb_image.h>
#include <string>
#include <unordered_map>
#include <vector>

struct sdlLauncher_t {
	struct hitEntry_t {
		std::string name;
		SDL_FRect rect{};
	};

	SDL_Window* window = nullptr;
	SDL_Renderer* renderer = nullptr;
	float scrollOffsetY = 0.0f;
	float maxScrollY = 0.0f;
	std::string hoveredName;
	std::unordered_map< std::string, SDL_Texture* > thumbTextures;

	SDL_Texture* loadThumbnail( const std::string& thumbFile ) {
		std::string key = thumbFile.empty() ? "folderIcon.png" : thumbFile;
		if ( auto it = thumbTextures.find( key ); it != thumbTextures.end() ) return ( it->second );
		std::filesystem::path fullPath = std::filesystem::path( PROJECT_ROOT_DIR ) / "thumbnails" / key;
		if ( !std::filesystem::exists( fullPath ) ) fullPath = std::filesystem::path( PROJECT_ROOT_DIR ) / "thumbnails" / "folderIcon.png";
		int w = 0, h = 0, ch = 0;
		stbi_uc* pixels = stbi_load( fullPath.string().c_str(), &w, &h, &ch, 4 );
		SDL_Texture* tex = nullptr;
		if ( pixels && w > 0 && h > 0 ) {
			SDL_Surface* surf = SDL_CreateSurfaceFrom( w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4 );
			if ( surf ) {
				tex = SDL_CreateTextureFromSurface( renderer, surf );
				SDL_DestroySurface( surf );
			}
			stbi_image_free( pixels );
		}
		thumbTextures[ key ] = tex;
		return ( tex );
	}
	std::string run( const char* exePath ) {
		if ( !SDL_Init( SDL_INIT_VIDEO ) ) return "";
		if ( !SDL_CreateWindowAndRenderer( "Violet - Project Launcher", 1040, 720, SDL_WINDOW_RESIZABLE, &window, &renderer ) ) {
			SDL_Quit();
			return "";
		}
		std::vector< const projectEntry_t* > demos, projects;
		for ( const auto& entry : projectRegistry_t::instance().entries ) {
			if ( entry.kind == projectKind_e::DEMO )
				demos.push_back( &entry );
			else
				projects.push_back( &entry );
		}
		std::string chosenProject;
		bool running = true;
		while ( running ) {
			int winW = 1040, winH = 720;
			SDL_GetWindowSize( window, &winW, &winH );
			float mouseX = -1.0f, mouseY = -1.0f;
			SDL_GetMouseState( &mouseX, &mouseY );

			SDL_Event ev;
			while ( SDL_PollEvent( &ev ) ) {
				if ( ev.type == SDL_EVENT_QUIT )
					running = false;
				else if ( ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE && ( ev.key.mod & SDL_KMOD_SHIFT ) )
					running = false;
				else if ( ev.type == SDL_EVENT_MOUSE_WHEEL )
					scrollOffsetY = std::clamp( scrollOffsetY - ev.wheel.y * 44.0f, 0.0f, maxScrollY );
			}

			float padX = std::max( 24.0f, float( winW ) * 0.05f );
			float gapX = std::max( 16.0f, float( winW ) * 0.025f );
			float tileW = std::max( 110.0f, ( float( winW ) - padX * 2.0f - gapX * 3.0f ) / 4.0f );
			float tileH = tileW * 9.0f / 16.0f;
			float rowStepY = tileH + 34.0f;
			int demoRows = int( ( demos.size() + 3 ) / 4 );
			float demoTopY = 76.0f;
			float projHdrY = demoTopY + float( demoRows ) * rowStepY + 18.0f;
			float projTopY = projHdrY + 26.0f;
			float projRowH = 46.0f;
			float totalH = projTopY + float( projects.size() ) * projRowH + 40.0f;
			maxScrollY = std::max( 0.0f, totalH - float( winH ) );
			scrollOffsetY = std::clamp( scrollOffsetY, 0.0f, maxScrollY );

			std::vector< hitEntry_t > hits;
			hoveredName.clear();
			for ( int i = 0; i < int( demos.size() ); ++i ) {
				float tx = padX + float( i % 4 ) * ( tileW + gapX );
				float ty = demoTopY + float( i / 4 ) * rowStepY - scrollOffsetY;
				SDL_FRect r{ tx, ty, tileW, tileH + 22.0f };
				hits.push_back( { demos[ i ]->name, r } );
				if ( mouseX >= r.x && mouseX < r.x + r.w && mouseY >= r.y && mouseY < r.y + r.h ) hoveredName = demos[ i ]->name;
			}
			for ( int i = 0; i < int( projects.size() ); ++i ) {
				float py = projTopY + float( i ) * projRowH - scrollOffsetY;
				SDL_FRect r{ padX, py, float( winW ) - padX * 2.0f, projRowH - 6.0f };
				hits.push_back( { projects[ i ]->name, r } );
				if ( mouseX >= r.x && mouseX < r.x + r.w && mouseY >= r.y && mouseY < r.y + r.h ) hoveredName = projects[ i ]->name;
			}

			static bool prevDown = false;
			bool currDown = ( SDL_GetMouseState( nullptr, nullptr ) & SDL_BUTTON_LMASK ) != 0;
			if ( currDown && !prevDown && !hoveredName.empty() ) {
				if ( const auto* entry = projectRegistry_t::instance().findEntry( hoveredName ) ) {
					if ( entry->kind == projectKind_e::DEMO ) {
						const char* args[] = { exePath, "--child", entry->name.c_str(), nullptr };
						if ( SDL_Process* proc = SDL_CreateProcess( args, false ) ) SDL_DestroyProcess( proc );
					} else {
						chosenProject = entry->name;
						running = false;
					}
				}
			}
			prevDown = currDown;

			SDL_SetRenderDrawColor( renderer, 14, 11, 24, 255 );
			SDL_RenderClear( renderer );
			SDL_SetRenderScale( renderer, 2.0f, 2.0f );
			SDL_SetRenderDrawColor( renderer, 230, 210, 255, 255 );
			SDL_RenderDebugText( renderer, ( padX ) * 0.5f, ( 18.0f - scrollOffsetY ) * 0.5f, "Violet Engine Launcher" );
			SDL_SetRenderScale( renderer, 1.0f, 1.0f );

			SDL_SetRenderDrawColor( renderer, 185, 155, 250, 255 );
			SDL_RenderDebugText( renderer, padX, 54.0f - scrollOffsetY, "ENGINE UTILITY DEMOS" );
			for ( int i = 0; i < int( demos.size() ); ++i ) {
				float tx = padX + float( i % 4 ) * ( tileW + gapX );
				float ty = demoTopY + float( i / 4 ) * rowStepY - scrollOffsetY;
				bool hov = ( hoveredName == demos[ i ]->name );
				SDL_FRect frameR{ tx - 2.0f, ty - 2.0f, tileW + 4.0f, tileH + 4.0f };
				SDL_SetRenderDrawColor( renderer, hov ? 205 : 88, hov ? 155 : 64, hov ? 255 : 142, 255 );
				SDL_RenderFillRect( renderer, &frameR );
				SDL_FRect innerR{ tx, ty, tileW, tileH };
				SDL_SetRenderDrawColor( renderer, 20, 16, 36, 255 );
				SDL_RenderFillRect( renderer, &innerR );
				if ( SDL_Texture* tex = loadThumbnail( demos[ i ]->thumbnailPath ) ) {
					float tw = 0, th = 0;
					SDL_GetTextureSize( tex, &tw, &th );
					if ( tw <= 32.0f && th <= 32.0f ) {
						float sz = std::min( 48.0f, tileH * 0.55f );
						SDL_FRect dst{ tx + ( tileW - sz ) * 0.5f, ty + ( tileH - sz ) * 0.5f, sz, sz };
						SDL_RenderTexture( renderer, tex, nullptr, &dst );
					} else {
						SDL_RenderTexture( renderer, tex, nullptr, &innerR );
					}
				}
				SDL_SetRenderDrawColor( renderer, hov ? 255 : 195, hov ? 240 : 175, hov ? 255 : 235, 255 );
				float lblX = tx + std::max( 0.0f, ( tileW - float( demos[ i ]->name.size() ) * 8.0f ) * 0.5f );
				SDL_RenderDebugText( renderer, lblX, ty + tileH + 6.0f, demos[ i ]->name.c_str() );
			}

			SDL_SetRenderDrawColor( renderer, 130, 225, 195, 255 );
			SDL_RenderDebugText( renderer, padX, projHdrY - scrollOffsetY, "PROJECTS" );
			for ( int i = 0; i < int( projects.size() ); ++i ) {
				float py = projTopY + float( i ) * projRowH - scrollOffsetY;
				bool hov = ( hoveredName == projects[ i ]->name );
				SDL_FRect rowR{ padX, py, float( winW ) - padX * 2.0f, projRowH - 6.0f };
				SDL_SetRenderDrawColor( renderer, hov ? 34 : 22, hov ? 26 : 17, hov ? 58 : 38, 255 );
				SDL_RenderFillRect( renderer, &rowR );
				SDL_SetRenderDrawColor( renderer, hov ? 200 : 80, hov ? 150 : 60, hov ? 255 : 125, 255 );
				SDL_RenderRect( renderer, &rowR );
				SDL_SetRenderDrawColor( renderer, hov ? 255 : 165, hov ? 240 : 235, hov ? 255 : 205, 255 );
				SDL_RenderDebugText( renderer, padX + 12.0f, py + 7.0f, projects[ i ]->name.c_str() );
				SDL_SetRenderDrawColor( renderer, 185, 180, 210, 255 );
				SDL_RenderDebugText( renderer, padX + 12.0f, py + 22.0f, projects[ i ]->description.c_str() );
			}
			SDL_RenderPresent( renderer );
			SDL_Delay( 8 );
		}
		for ( auto& [ k, tex ] : thumbTextures )
			if ( tex ) SDL_DestroyTexture( tex );
		SDL_DestroyRenderer( renderer );
		SDL_DestroyWindow( window );
		SDL_Quit();
		return ( chosenProject );
	}
};

int main( int argc, char* argv[] ) {
	std::filesystem::current_path( PROJECT_ROOT_DIR );
	auto& registry = projectRegistry_t::instance();
	if ( argc >= 2 && std::string( argv[ 1 ] ) == "sourcedump" ) {
		std::string target = ( argc >= 3 ) ? argv[ 2 ] : "Demo";
		bool dumpAll = ( target == "all" );
		terminal_t::runSourceDump( dumpAll ? "Demo" : target, dumpAll );
		return ( 0 );
	}
	std::string activeEntry = "Launcher";
	std::string thumbOut;
	bool oneshot = false;
	for ( int i = 1; i < argc; ++i ) {
		std::string arg = argv[ i ];
		if ( arg == "--child" ) continue;
		if ( arg == "--oneshot" ) {
			oneshot = true;
			continue;
		}
		if ( arg == "--capture-thumb" && i + 1 < argc )
			thumbOut = argv[ ++i ];
		else if ( ( arg == "--project" || arg == "-p" ) && i + 1 < argc )
			activeEntry = argv[ ++i ];
		else if ( !arg.empty() && arg[ 0 ] != '-' )
			activeEntry = arg;
	}
	while ( true ) {
		registry.switchRequested = false;
		if ( activeEntry == "Launcher" ) {
			sdlLauncher_t launcher;
			std::string picked = launcher.run( argv[ 0 ] );
			if ( picked.empty() ) break;
			activeEntry = picked;
			continue;
		}
		const auto* entry = registry.findEntry( activeEntry );
		if ( !entry ) {
			activeEntry = "Launcher";
			continue;
		}
		auto appInstance = entry->createFn();
		appInstance->autoThumbOutPath = thumbOut;
		appInstance->oneshotMode = oneshot;
		std::string title = "Violet - " + entry->name;
		int initW = thumbOut.empty() ? 0 : appInstance->thumbCaptureW;
		int initH = thumbOut.empty() ? 0 : appInstance->thumbCaptureH;
		if ( !appInstance->init( title.c_str(), initW, initH ) ) return ( 1 );
		appInstance->terminal.activeProjectName = entry->name;
		appInstance->codeInspector.loadFiles( entry->name, entry->sourceFiles );
		appInstance->codeInspector.visible = false;
		appInstance->mainLoop();
		appInstance->shutdown();
		appInstance.reset();
		if ( !thumbOut.empty() || oneshot ) break;
		if ( registry.switchRequested ) {
			activeEntry = registry.nextProjectName;
			continue;
		}
		break;
	}
	return ( 0 );
}
