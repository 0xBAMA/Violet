cmake_minimum_required( VERSION 3.16 )
project( Violet LANGUAGES C CXX )
set( CMAKE_C_STANDARD 11 )

set( CMAKE_CXX_STANDARD 20 )
set( CMAKE_CXX_STANDARD_REQUIRED ON )

set( CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}" )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}" )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}" )

# Keep all fetched dependencies organized in third_party/
set( FETCHCONTENT_BASE_DIR "${CMAKE_SOURCE_DIR}/third_party" CACHE PATH "" FORCE )

include( FetchContent )

fetchcontent_declare( SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG main GIT_SHALLOW TRUE )
set( SDL_SHARED OFF CACHE BOOL "" FORCE )
set( SDL_X11_XTEST OFF CACHE BOOL "" FORCE )
set( SDL_WAYLAND OFF CACHE BOOL "" FORCE )
set( SDL_STATIC ON CACHE BOOL "" FORCE )

fetchcontent_declare( fmt GIT_REPOSITORY https://github.com/fmtlib/fmt.git GIT_TAG 12.2.1 GIT_SHALLOW TRUE )
fetchcontent_declare( glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.1 GIT_SHALLOW TRUE )
fetchcontent_declare( vk-bootstrap GIT_REPOSITORY https://github.com/charles-lunarg/vk-bootstrap.git GIT_TAG main GIT_SHALLOW TRUE )
fetchcontent_declare( vma GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git GIT_TAG master GIT_SHALLOW TRUE )
fetchcontent_declare( volk GIT_REPOSITORY https://github.com/zeux/volk.git GIT_TAG master GIT_SHALLOW TRUE )
fetchcontent_declare( stb GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG master GIT_SHALLOW TRUE )
fetchcontent_declare( tinybvh GIT_REPOSITORY https://github.com/jbikker/tinybvh.git GIT_TAG main GIT_SHALLOW TRUE )
fetchcontent_declare( glslang GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git GIT_TAG main GIT_SHALLOW TRUE )
set( ENABLE_OPT OFF CACHE BOOL "" FORCE )
set( ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE )
fetchcontent_declare( tinyexr GIT_REPOSITORY https://github.com/syoyo/tinyexr.git GIT_TAG v1.0.12 GIT_SHALLOW TRUE )
fetchcontent_declare( happly GIT_REPOSITORY https://github.com/nmwsharp/happly.git GIT_TAG master GIT_SHALLOW TRUE )
fetchcontent_declare( violet_basic_materials GIT_REPOSITORY https://github.com/0xBAMA/Violet-Basic-Materials.git GIT_TAG main GIT_SHALLOW TRUE )
fetchcontent_makeavailable( SDL3 fmt glm vk-bootstrap vma volk glslang stb tinybvh tinyexr happly violet_basic_materials )
add_library( tinyexr_lib INTERFACE )
target_include_directories( tinyexr_lib INTERFACE "${tinyexr_SOURCE_DIR}" "${tinyexr_SOURCE_DIR}/deps/miniz" )

# STB doesn't have a CMakeLists.txt, create a library for it
fetchcontent_getproperties( stb )
add_library( stb_libs STATIC src/stbImpl.cpp )
target_include_directories( stb_libs PUBLIC ${stb_SOURCE_DIR} ${stb_SOURCE_DIR}/deprecated )

find_package( Vulkan QUIET )
if( NOT Vulkan_FOUND )
	fetchcontent_declare( Vulkan-Headers GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git GIT_TAG main GIT_SHALLOW TRUE )
	fetchcontent_makeavailable( Vulkan-Headers )
	set( VULKAN_HEADERS Vulkan::Headers )
else()
	set( VULKAN_HEADERS Vulkan::Headers )
endif()

# Core Violet Engine Library (compiled once)
add_library( violetEngine STATIC src/vk/vkCore.cpp src/tinyBvhImpl.cpp src/tinyExrImpl.cpp "${tinyexr_SOURCE_DIR}/deps/miniz/miniz.c" )
target_include_directories( violetEngine PUBLIC ${tinybvh_SOURCE_DIR} )
target_include_directories( violetEngine PUBLIC src )
target_include_directories( violetEngine PUBLIC ${happly_SOURCE_DIR} )
target_compile_definitions( violetEngine PUBLIC PROJECT_ROOT_DIR="${CMAKE_SOURCE_DIR}" )
if( MSVC )
	target_compile_options( violetEngine PUBLIC /utf-8 /arch:AVX2 /MP /bigobj )
else()
	target_compile_options( violetEngine PUBLIC -mavx2 -mfma )
endif()

target_link_libraries( violetEngine PUBLIC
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
	stb_libs
	tinyexr_lib
)

# Auto-discover all projects in projects/*/main.cpp
file( GLOB_RECURSE PROJECT_MAINS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/projects/*/main.cpp" )

foreach( MAIN_FILE ${PROJECT_MAINS} )
	get_filename_component( PROJECT_DIR ${MAIN_FILE} DIRECTORY )
	get_filename_component( PROJECT_NAME ${PROJECT_DIR} NAME )

	file( GLOB_RECURSE PROJECT_SOURCES CONFIGURE_DEPENDS "${PROJECT_DIR}/*.cpp" )

	add_executable( ${PROJECT_NAME} ${PROJECT_SOURCES} )
	target_link_libraries( ${PROJECT_NAME} PRIVATE violetEngine )
	target_include_directories( ${PROJECT_NAME} PRIVATE "${PROJECT_DIR}" )
	target_compile_definitions( ${PROJECT_NAME} PRIVATE APP_DIR="${PROJECT_DIR}" )
endforeach()



