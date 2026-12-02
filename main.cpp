#include <SDL3/SDL_main.h>
#include <filesystem>
#include "engine.h"

struct violetApp_t : public engineBase_t {
	void onInit() override {
		computeConfig_t cfg;
		cfg.name       = "Hello Compute";
		cfg.shaderPath = "shaders/hello.comp";
		cfg.descriptors = {
			{ 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ & ]() { return ( resource_t( drawImage.imageView[ 0 ] ) ); } }
		};
		cfg.dispatch = [ & ]( VkCommandBuffer cmd ) {
			vkCmdDispatch( cmd, ( drawExtent.width + 15 ) / 16, ( drawExtent.height + 15 ) / 16, 1 );
		};
		pipelines.add( cfg );
	}

	void onRecord( VkCommandBuffer cmd ) override {
		if ( auto* pipe = pipelines.get( "Hello Compute" ) ) {
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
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
