#!/usr/bin/env bash
set -e

if [ -z "$1" ]; then
echo "Usage: ./scripts/new_project.sh <ProjectName>"
exit 1
fi

NAME="$1"
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
PROJECT_DIR="$ROOT_DIR/projects/$NAME"

if [ -d "$PROJECT_DIR" ]; then
echo "Error: Project '$NAME' already exists at $PROJECT_DIR"
exit 1
fi

mkdir -p "$PROJECT_DIR/shaders"
CAMEL_NAME="$(echo "${NAME:0:1}" | tr '[:upper:]' '[:lower:]')${NAME:1}App_t"

cat <<EOF > "$PROJECT_DIR/main.cpp"
// =============================================================================
// main.cpp - $NAME Application Entry Point
// =============================================================================
#include "engine.h"
#include <SDL3/SDL_main.h>
#include <filesystem>

struct $CAMEL_NAME : public engineBase_t {
    void onInit() override {}

    void onUpdate( float dt ) override {}

    void onRecord( VkCommandBuffer cmd ) override {
        VkClearColorValue clearBlack  = { { 0.0f, 0.0f, 0.0f, 1.0f } };
        VkImageSubresourceRange range = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
        vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_GENERAL, &clearBlack, 1, &range );
    }

    void onShutdown() override {}
};

int main( int argc, char* argv[] ) {
    std::filesystem::current_path( PROJECT_ROOT_DIR );
    $CAMEL_NAME app;
    if ( !app.init( "$NAME" ) ) return ( 1 );
    app.mainLoop();
    app.shutdown();
    return ( 0 );
}
EOF

echo "Created project '$NAME' at projects/$NAME"
echo "Run it with: ./scripts/build.sh $NAME"