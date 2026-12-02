cmake_minimum_required( VERSION 3.16 )
project( Violet LANGUAGES CXX )

set( CMAKE_CXX_STANDARD 20 )
set( CMAKE_CXX_STANDARD_REQUIRED ON )

set( CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}" )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}" )
set( CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}" )

include( FetchContent )
FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG main
    GIT_SHALLOW TRUE
)
set( SDL_SHARED OFF CACHE BOOL "" FORCE )
set( SDL_X11_XTEST OFF CACHE BOOL "" FORCE )
set( SDL_WAYLAND OFF CACHE BOOL "" FORCE )
set( SDL_STATIC ON CACHE BOOL "" FORCE )
FetchContent_MakeAvailable( SDL3 )

FetchContent_Declare(
    fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG 11.1.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable( fmt )

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable( glm )

find_package( Vulkan QUIET )
if( Vulkan_FOUND )
    message( STATUS "Vulkan SDK found on system." )
    set( VULKAN_LIBS Vulkan::Vulkan )
else()
    message( STATUS "Vulkan SDK not found - fetching Vulkan-Headers + volk..." )
    FetchContent_Declare(
        Vulkan-Headers
        GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
        GIT_TAG main
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable( Vulkan-Headers )
    FetchContent_Declare(
        volk
        GIT_REPOSITORY https://github.com/zeux/volk.git
        GIT_TAG master
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable( volk )
    set( VULKAN_LIBS Vulkan::Headers volk::volk )
endif()

add_executable( ${PROJECT_NAME} main.cpp )

target_include_directories( ${PROJECT_NAME} PRIVATE src )

target_compile_definitions( ${PROJECT_NAME} PRIVATE
    PROJECT_ROOT_DIR="${CMAKE_SOURCE_DIR}"
)

target_link_libraries( ${PROJECT_NAME} PRIVATE
    SDL3::SDL3-static
    ${VULKAN_LIBS}
    fmt::fmt
    glm::glm
)
