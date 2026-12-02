cmake_minimum_required( VERSION 3.16 )
project( Violet LANGUAGES CXX )

set( CMAKE_CXX_STANDARD 20 )
set( CMAKE_CXX_STANDARD_REQUIRED ON )

set( CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}" )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}" )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}" )

# Keep all fetched dependencies organized in third_party/
set( FETCHCONTENT_BASE_DIR "${CMAKE_SOURCE_DIR}/third_party" CACHE PATH "" FORCE )

include( FetchContent )

FetchContent_Declare( SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG main GIT_SHALLOW TRUE )
set( SDL_SHARED OFF CACHE BOOL "" FORCE )
set( SDL_X11_XTEST OFF CACHE BOOL "" FORCE )
set( SDL_WAYLAND OFF CACHE BOOL "" FORCE )
set( SDL_STATIC ON CACHE BOOL "" FORCE )

FetchContent_Declare( fmt GIT_REPOSITORY https://github.com/fmtlib/fmt.git GIT_TAG 11.1.4 GIT_SHALLOW TRUE )
FetchContent_Declare( glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.1 GIT_SHALLOW TRUE )
FetchContent_Declare( vk-bootstrap GIT_REPOSITORY https://github.com/charles-lunarg/vk-bootstrap.git GIT_TAG main GIT_SHALLOW TRUE )
FetchContent_Declare( vma GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git GIT_TAG master GIT_SHALLOW TRUE )
FetchContent_Declare( volk GIT_REPOSITORY https://github.com/zeux/volk.git GIT_TAG master GIT_SHALLOW TRUE )

FetchContent_Declare( glslang GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git GIT_TAG main GIT_SHALLOW TRUE )
set( ENABLE_OPT OFF CACHE BOOL "" FORCE )
set( ENABLE_HLSL OFF CACHE BOOL "" FORCE )
set( ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE )
set( BUILD_TESTING OFF CACHE BOOL "" FORCE )
set( SKIP_GLSLANG_INSTALL ON CACHE BOOL "" FORCE )

FetchContent_MakeAvailable( SDL3 fmt glm vk-bootstrap vma volk glslang )

find_package( Vulkan QUIET )
if( NOT Vulkan_FOUND )
	FetchContent_Declare( Vulkan-Headers GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git GIT_TAG main GIT_SHALLOW TRUE )
	FetchContent_MakeAvailable( Vulkan-Headers )
	set( VULKAN_HEADERS Vulkan::Headers )
else()
	set( VULKAN_HEADERS Vulkan::Headers )
endif()

add_executable( ${PROJECT_NAME} main.cpp src/vk/vkCore.cpp )
target_include_directories( ${PROJECT_NAME} PRIVATE src )
target_compile_definitions( ${PROJECT_NAME} PRIVATE PROJECT_ROOT_DIR="${CMAKE_SOURCE_DIR}" )
if( MSVC )
target_compile_options( ${PROJECT_NAME} PRIVATE /utf-8 )
endif()

target_link_libraries( ${PROJECT_NAME} PRIVATE
	SDL3::SDL3-static
	${VULKAN_HEADERS}
	volk::volk
	vk-bootstrap::vk-bootstrap
	GPUOpen::VulkanMemoryAllocator
	glslang
	glslang-default-resource-limits
	SPIRV
	fmt::fmt
	glm::glm
)
