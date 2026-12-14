#!/usr/bin/env bash
set -e

if [ -z "$1" ]; then
    echo "Usage: ./scripts/new_project.sh <ProjectName> [--demo]"
    exit 1
fi

NAME="$1"
IS_DEMO="${2:-}"
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"

if [ "$IS_DEMO" = "--demo" ]; then
    SUBFOLDER="projects/Demos/$NAME"
    SUFFIX="Demo"
    MACRO="VIOLET_REGISTER_DEMO"
else
    SUBFOLDER="projects/$NAME"
    SUFFIX="App"
    MACRO="VIOLET_REGISTER_PROJECT"
fi

PROJECT_DIR="$ROOT_DIR/$SUBFOLDER"
if [ -d "$PROJECT_DIR" ]; then
    echo "Error: Target '$NAME' already exists at $PROJECT_DIR"
    exit 1
fi

mkdir -p "$PROJECT_DIR/shaders"
CAMEL_BASE="$(echo "${NAME:0:1}" | tr '[:upper:]' '[:lower:]')${NAME:1}"
APP_TYPE="${CAMEL_BASE}${SUFFIX}_t"
FILE_NAME="${CAMEL_BASE}${SUFFIX}.cpp"

cat <<EOF > "$PROJECT_DIR/$FILE_NAME"
// =============================================================================
// $FILE_NAME - $NAME Application Implementation
// =============================================================================
#include "engine.h"

namespace {

struct $APP_TYPE : public engineBase_t {
    void onInit() override {}

    void onUpdate( float dt ) override {}

    void onRecord( VkCommandBuffer cmd ) override {
        VkClearColorValue clearBlack  = { { 0.032f, 0.024f, 0.056f, 1.0f } };
        VkImageSubresourceRange range = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
        vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_GENERAL, &clearBlack, 1, &range );
    }

    void onShutdown() override {}
};

} // namespace

$MACRO( "$NAME", "$NAME description", "assets/folderIcon.png", $APP_TYPE, "$SUBFOLDER/$FILE_NAME" );
EOF

echo "Created $SUBFOLDER/$FILE_NAME"
echo "Build and run with: ./scripts/build.sh $NAME"
