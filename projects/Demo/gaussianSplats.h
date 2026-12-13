#ifndef GAUSSIANSPLATS_H
#define GAUSSIANSPLATS_H

#include "image.h"
#include "inputHandler.h"
#include "textRenderer.h"
#include "vk/bindlessRegistry.h"
#include "vk/pipelineManager.h"
#include "vk/textureManager.h"
#include "vk/vulkanContext.h"
#include "win98Gui.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fmt/format.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <happly.h>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <tiny_bvh.h>
#include <vector>

struct alignas( 16 ) gaussianSplatPacked_t {
	glm::vec4 centroidOpacity{ 0.0f };
	glm::vec4 harmonics[ 16 ]{};
	glm::vec4 scale{ 0.0f };
	glm::vec4 rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
};

struct alignas( 16 ) splatsGpuConfig_t {
	uint32_t indexOrderSelect = 0, numSplats = 0, renderMode = 0;
	float opacityCutoff = 0.01f;
	glm::mat4 viewMatrix{ 1.0f }, projMatrix{ 1.0f }, invViewProj{ 1.0f };
	glm::ivec2 splatFramebufferSize{ 1280, 720 };
	float apertureRadius = 0.0f;
	float focusDistance  = 2.8f;
	glm::vec4 cameraPosition{ 0.0f, 0.0f, 3.0f, 1.0f };
};
struct splatEntry_t {
	std::string folderName;
	std::filesystem::path plyPath;
	uintmax_t fileBytes = 0;
};

struct gaussianSplatApp_t {
	vulkanContext_t* vkCtx	     = nullptr;
	pipelineManager_t* pipelines = nullptr;
	win98Manager_t* gui	     = nullptr;
	textRenderer_t* text	     = nullptr;
	allocatedBuffer_t splatsBuffer{}, indicesBuffer{}, configBuffer{}, bvhNodeBuffer{}, sortedSplatsBuffer{};
	tinybvh::BVH cpuBvh;
	allocatedImage_t* targetDrawImg = nullptr;
	bindlessRegistry_t* bindlessRef = nullptr;
	allocatedImage_t adamR{}, adamG{}, adamB{}, adamC{}, adamOut{};
	uint32_t adamTexId = bindless::INVALID_HANDLE, adamW = 0, adamH = 0, bvhNodeCount = 0;
	uint64_t totalSparseRays = 0;
	glm::mat4 prevCamView{ 0.0f };
	uint32_t prevRenderMode = 99u;
	int prevRayBudget	= 0;
	std::vector< gaussianSplatPacked_t > splats;
	std::vector< uint32_t > indices;
	std::vector< splatEntry_t > entries;
	int selectedIdx = 0, loadedIdx = -1, shDegree = 0;
	glm::vec3 center{ 0.0f }, orbitTarget{ 0.0f };
	float radius = 1.5f, orbitYaw = 0.35f, orbitPitch = 0.25f, orbitDistance = 2.8f, fovDeg = 50.0f, customFocusDist = -1.0f, prevAperture = 0.0f;
	bool focusResetPending = false;
	bool open	       = false;
	std::string status     = "Select a folder from ../splats/";

	static int calcOrder( const glm::vec3& d ) {
		int signs = ( ( d.x < 0.0f ) ? 4 : 0 ) | ( ( d.y < 0.0f ) ? 2 : 0 ) | ( ( d.z < 0.0f ) ? 1 : 0 );
		float ax = std::fabs( d.x ), ay = std::fabs( d.y ), az = std::fabs( d.z );
		if ( ax > ay && ax > az ) return ( ay > az ? 0 : 8 ) + signs;
		if ( ay > az ) return ( ax > az ? 16 : 24 ) + signs;
		return ( ax > ay ? 32 : 40 ) + signs;
	}

	void scanSplatsFolder() {
		namespace fs = std::filesystem;
		entries.clear();
		std::error_code ec;
		fs::path root = fs::path( PROJECT_ROOT_DIR ) / ".." / "splats";
		if ( !fs::exists( root, ec ) ) root = fs::path( "../splats" );
		if ( !fs::exists( root, ec ) || !fs::is_directory( root, ec ) ) {
			status = "Folder ../splats/ not found";
			return;
		}
		for ( const auto& e : fs::directory_iterator( root, fs::directory_options::skip_permission_denied, ec ) ) {
			fs::path ply = e.path() / "scene.ply";
			if ( e.is_directory( ec ) && fs::exists( ply, ec ) )
				entries.push_back( { e.path().filename().string(), ply, fs::file_size( ply, ec ) } );
		}
		std::sort( entries.begin(), entries.end(), []( auto& a, auto& b ) { return a.folderName < b.folderName; } );
		selectedIdx = 0;
		status	    = entries.empty() ? "No */scene.ply in ../splats/" : fmt::format( "Found {} model(s)", entries.size() );
	}
	void unloadScene() {
		if ( vkCtx && vkCtx->device != VK_NULL_HANDLE ) vkDeviceWaitIdle( vkCtx->device );
		if ( vkCtx ) {
			if ( splatsBuffer.buffer ) {
				vkCtx->destroyBuffer( splatsBuffer );
				splatsBuffer = {};
			}
			if ( indicesBuffer.buffer ) {
				vkCtx->destroyBuffer( indicesBuffer );
				indicesBuffer = {};
			}
			if ( bvhNodeBuffer.buffer ) {
				vkCtx->destroyBuffer( bvhNodeBuffer );
				bvhNodeBuffer = {};
			}

			if ( sortedSplatsBuffer.buffer ) {
				vkCtx->destroyBuffer( sortedSplatsBuffer );
				sortedSplatsBuffer = {};
			}
			bvhNodeCount = 0;
		}
		splats.clear();
		indices.clear();
		loadedIdx	= -1;
		totalSparseRays = 0;
		customFocusDist = -1.0f;
	}

	void computeBoundsAndSort() {
		const uint32_t n = uint32_t( splats.size() );
		if ( n == 0 ) return;
		glm::vec3 sum( 0.0f );
		for ( const auto& s : splats )
			sum += glm::vec3( s.centroidOpacity );
		center = sum / float( n );
		std::vector< float > dists( n );
		for ( uint32_t i = 0; i < n; ++i )
			dists[ i ] = glm::length( glm::vec3( splats[ i ].centroidOpacity ) - center );
		size_t p95 = size_t( float( n - 1 ) * 0.95f );
		std::nth_element( dists.begin(), dists.begin() + p95, dists.end() );
		radius	      = std::max( dists[ p95 ] * 1.5f, 0.25f );
		orbitTarget   = center;
		orbitDistance = radius * 2.2f;

		// Deterministic canonical direction for each of the 48 IQ volumetric-sort slots
		glm::vec3 slotDirs[ 48 ]{};
		for ( int s = 0; s < 48; ++s ) {
			int perm = s / 8, signs = s % 8;
			float sx = ( signs & 4 ) ? -1.0f : 1.0f, sy = ( signs & 2 ) ? -1.0f : 1.0f, sz = ( signs & 1 ) ? -1.0f : 1.0f;
			glm::vec3 d( 0.0f );
			if ( perm == 0 )
				d = { 1.0f * sx, 0.5f * sy, 0.25f * sz };
			else if ( perm == 1 )
				d = { 1.0f * sx, 0.25f * sy, 0.5f * sz };
			else if ( perm == 2 )
				d = { 0.5f * sx, 1.0f * sy, 0.25f * sz };
			else if ( perm == 3 )
				d = { 0.25f * sx, 1.0f * sy, 0.5f * sz };
			else if ( perm == 4 )
				d = { 0.5f * sx, 0.25f * sy, 1.0f * sz };
			else
				d = { 0.25f * sx, 0.5f * sy, 1.0f * sz };
			slotDirs[ s ] = glm::normalize( d );
		}

		indices.resize( size_t( 48 ) * size_t( n ) );
		std::atomic< int > nextSlot{ 0 };
		uint32_t numWorkers = std::max( 1u, std::min( 48u, std::thread::hardware_concurrency() ) );
		std::vector< std::jthread > workers;
		workers.reserve( numWorkers );
		for ( uint32_t t = 0; t < numWorkers; ++t ) {
			workers.emplace_back( [ & ]() {
				std::vector< float > proj( n );
				while ( true ) {
					int slot = nextSlot.fetch_add( 1, std::memory_order_relaxed );
					if ( slot >= 48 ) break;
					glm::vec3 v   = slotDirs[ slot ];
					uint32_t* dst = indices.data() + size_t( slot ) * n;
					for ( uint32_t i = 0; i < n; ++i ) {
						dst[ i ]  = i;
						proj[ i ] = glm::dot( v, glm::vec3( splats[ i ].centroidOpacity ) );
					}
					std::sort( dst, dst + n, [ & ]( uint32_t a, uint32_t b ) { return proj[ a ] > proj[ b ]; } );
				}
			} );
		}
	}
	bool loadEntry( int idx ) {
		if ( idx < 0 || idx >= int( entries.size() ) ) return false;
		unloadScene();
		try {
			fmt::print( "[Splats] Reading {} ({:.1f} MB)...\n", entries[ idx ].folderName,
				    double( entries[ idx ].fileBytes ) / 1048576.0 );
			fflush( stdout );
			happly::PLYData ply( entries[ idx ].plyPath.string() );
			auto& vert = ply.getElement( "vertex" );
			size_t n   = vert.count;
			splats.assign( n, gaussianSplatPacked_t{} );
			auto vx = vert.getProperty< float >( "x" ), vy = vert.getProperty< float >( "y" ), vz = vert.getProperty< float >( "z" );
			auto r0 = vert.getProperty< float >( "rot_0" ), r1 = vert.getProperty< float >( "rot_1" ),
			     r2 = vert.getProperty< float >( "rot_2" ), r3 = vert.getProperty< float >( "rot_3" );
			auto s0 = vert.getProperty< float >( "scale_0" ), s1 = vert.getProperty< float >( "scale_1" ),
			     s2	 = vert.getProperty< float >( "scale_2" );
			auto op	 = vert.getProperty< float >( "opacity" );
			auto dc0 = vert.getProperty< float >( "f_dc_0" ), dc1 = vert.getProperty< float >( "f_dc_1" ),
			     dc2 = vert.getProperty< float >( "f_dc_2" );
			for ( size_t i = 0; i < n; ++i ) {
				splats[ i ].centroidOpacity = { vx[ i ], vy[ i ], vz[ i ], op[ i ] };
				splats[ i ].rotation	    = { r0[ i ], r1[ i ], r2[ i ], r3[ i ] };
				splats[ i ].scale	    = { s0[ i ], s1[ i ], s2[ i ], 0.0f };
				splats[ i ].harmonics[ 0 ]  = { dc0[ i ], dc1[ i ], dc2[ i ], 1.0f };
			}
			int rest = 0;
			for ( const auto& p : vert.getPropertyNames() )
				if ( p.rfind( "f_rest_", 0 ) == 0 ) rest++;
			int perCh = std::min( 15, rest / 3 );
			shDegree  = ( perCh >= 15 ) ? 3 : ( perCh >= 8 ) ? 2 : ( perCh >= 3 ) ? 1 : 0;
			std::vector< std::vector< float > > restCols( size_t( 3 * perCh ) );
			for ( int idxRest = 0; idxRest < 3 * perCh; ++idxRest ) {
				std::string prop = fmt::format( "f_rest_{}", idxRest );
				if ( vert.hasProperty( prop ) ) restCols[ idxRest ] = vert.getProperty< float >( prop );
			}
			fmt::print( "[Splats] Unpacking {} splats across {} threads...\n", n, std::thread::hardware_concurrency() );
			fflush( stdout );
			uint32_t packThreads = std::max( 1u, std::thread::hardware_concurrency() );
			size_t chunk	     = ( n + packThreads - 1 ) / packThreads;
			{
				std::vector< std::jthread > packWorkers;
				for ( uint32_t t = 0; t < packThreads; ++t ) {
					size_t i0 = size_t( t ) * chunk, i1 = std::min( n, i0 + chunk );
					if ( i0 >= i1 ) break;
					packWorkers.emplace_back( [ &, i0, i1 ]() {
						for ( int c = 0; c < 3; ++c )
							for ( int k = 0; k < perCh; ++k ) {
								const auto& col = restCols[ c * perCh + k ];
								if ( col.empty() ) continue;
								for ( size_t i = i0; i < i1; ++i )
									splats[ i ].harmonics[ 1 + k ][ c ] = col[ i ];
							}
					} );
				}
			}
			computeBoundsAndSort();
			splatsBuffer = vkCtx->createBuffer( n * sizeof( gaussianSplatPacked_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
							    VMA_MEMORY_USAGE_CPU_TO_GPU, "SplatVerts" );
			std::memcpy( splatsBuffer.info.pMappedData, splats.data(), n * sizeof( gaussianSplatPacked_t ) );
			indicesBuffer = vkCtx->createBuffer( indices.size() * sizeof( uint32_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
							     VMA_MEMORY_USAGE_CPU_TO_GPU, "SplatIndices" );
			std::memcpy( indicesBuffer.info.pMappedData, indices.data(), indices.size() * sizeof( uint32_t ) );

			fmt::print( "[Splats] Building TinyBVH over {} 3-sigma bounds...\n", n );
			fflush( stdout );
			std::vector< tinybvh::bvhvec4 > aabbs( n * 2 );
			for ( size_t i = 0; i < n; ++i ) {
				glm::vec3 sig =
				    3.0f * glm::exp( glm::clamp( glm::vec3( splats[ i ].scale ), glm::vec3( -12.0f ), glm::vec3( 4.0f ) ) );
				glm::quat q = glm::normalize(
				    glm::quat( splats[ i ].rotation.x, splats[ i ].rotation.y, splats[ i ].rotation.z, splats[ i ].rotation.w ) );
				glm::mat3 R  = glm::mat3_cast( q );
				glm::vec3 ax = R[ 0 ] * sig.x, ay = R[ 1 ] * sig.y, az = R[ 2 ] * sig.z;
				glm::vec3 ext	   = glm::sqrt( ax * ax + ay * ay + az * az ) + glm::vec3( 1e-3f );
				glm::vec3 c	   = glm::vec3( splats[ i ].centroidOpacity );
				aabbs[ i * 2 + 0 ] = tinybvh::bvhvec4( c.x - ext.x, c.y - ext.y, c.z - ext.z, 0.0f );
				aabbs[ i * 2 + 1 ] = tinybvh::bvhvec4( c.x + ext.x, c.y + ext.y, c.z + ext.z, 0.0f );
			}
			cpuBvh.BuildAABB( aabbs.data(), uint32_t( n ) );
			bvhNodeCount = cpuBvh.usedNodes;
			std::vector< gaussianSplatPacked_t > sorted( n );
			for ( size_t i = 0; i < n; ++i )
				sorted[ i ] = splats[ cpuBvh.primIdx[ i ] ];
			std::vector< uint32_t > nodeDepths( bvhNodeCount, 0xFFFFFFFFu );
			( void )nodeDepths;
			std::vector< std::pair< uint32_t, uint32_t > > stk = { { 0u, 0u } };
			while ( !stk.empty() ) {
				auto [ ni, d ] = stk.back();
				stk.pop_back();
				if ( ni >= bvhNodeCount ) continue;
				nodeDepths[ ni ] = d;
				const auto& nd	 = cpuBvh.bvhNode[ ni ];
				if ( !nd.isLeaf() ) {
					stk.push_back( { nd.leftFirst, d + 1u } );
					stk.push_back( { nd.leftFirst + 1u, d + 1u } );
				}
			}
			bvhNodeBuffer = vkCtx->createBuffer( size_t( bvhNodeCount ) * sizeof( tinybvh::BVH::BVHNode ),
							     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "SplatBvhNodes" );
			std::memcpy( bvhNodeBuffer.info.pMappedData, cpuBvh.bvhNode, size_t( bvhNodeCount ) * sizeof( tinybvh::BVH::BVHNode ) );

			sortedSplatsBuffer = vkCtx->createBuffer( n * sizeof( gaussianSplatPacked_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
								  VMA_MEMORY_USAGE_CPU_TO_GPU, "SplatBvhSorted" );
			std::memcpy( sortedSplatsBuffer.info.pMappedData, sorted.data(), n * sizeof( gaussianSplatPacked_t ) );
			fmt::print( "\n[Splats] Uploading GPU buffers...\n" );
			fflush( stdout );
			loadedIdx = idx;
			status	  = fmt::format( "Loaded {} ({} splats)", entries[ idx ].folderName, n );
			VIOLET_LOG( "{}", status );
			return true;
		} catch ( const std::exception& e ) {
			status = fmt::format( "Error: {}", e.what() );
			VIOLET_ERR( "{}", status );
			return false;
		}
	}
	void init( vulkanContext_t* ctx, pipelineManager_t* pm, win98Manager_t* gm, textRenderer_t* tr, textureManager_t& textures,
		   allocatedImage_t* drawImg, allocatedImage_t* pickImg, allocatedImage_t* depthImg, bindlessRegistry_t* reg = nullptr ) {
		vkCtx	  = ctx;
		pipelines = pm;
		gui	  = gm;
		text	  = tr;
		image4u_t thumb{ 400, 225 };
		thumb.clearTo( { { 14, 11, 24, 255 } } );
		for ( int i = 0; i < 160; ++i ) {
			float t = float( i ) * 0.25f, r = 16.0f + float( i ) * 0.38f;
			int cx = int( 200 + std::cos( t ) * r * 1.4f ), cy = int( 112 + std::sin( t * 1.3f ) * r * 0.75f );
			for ( int dy = -4; dy <= 4; ++dy )
				for ( int dx = -7; dx <= 7; ++dx )
					if ( dx * dx * 0.4f + dy * dy <= 20.0f )
						thumb.setAt( uint32_t( std::clamp( cx + dx, 0, 399 ) ), uint32_t( std::clamp( cy + dy, 0, 224 ) ),
							     { { 170, 140, 245, 255 } } );
		}
		textures.uploadRGBA8( "splatsMenuThumb", thumb );
		scanSplatsFolder();
		configBuffer =
		    vkCtx->createBuffer( sizeof( splatsGpuConfig_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "SplatCfg" );

		rasterConfig_t cfg{};
		cfg.name	   = "Demo_GaussianSplats";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/Demo/shaders/splat.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/Demo/shaders/splat.frag";
		cfg.drawImage	   = drawImg;
		cfg.pickImage	   = pickImg;
		cfg.depthImage	   = depthImg;
		cfg.blendMode	   = blendMode_t::ALPHA;
		cfg.depthTest = cfg.depthWrite = false;
		cfg.descriptors		       = {
			   { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( indicesBuffer.buffer ); } },
			   { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( splatsBuffer.buffer ); } },
			   { 2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( splatsGpuConfig_t ), 0,
				     [ this ]() { return resource_t( configBuffer.buffer ); } } };
		pipelines->add( cfg );

		targetDrawImg = drawImg;
		bindlessRef   = reg;
		computeConfig_t rtCfg{};
		rtCfg.name	  = "Demo_GaussianSplatsRT";
		rtCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/Demo/shaders/splatRaytrace.comp";
		rtCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( targetDrawImg ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( bvhNodeBuffer.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( sortedSplatsBuffer.buffer ); } },
		    { 3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( splatsGpuConfig_t ), 0,
		      [ this ]() { return resource_t( configBuffer.buffer ); } },
		    { 4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamR ); } },
		    { 5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamG ); } },
		    { 6, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamB ); } },
		    { 7, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamC ); } } };
		pipelines->add( rtCfg );

		computeConfig_t acCfg{};
		acCfg.name	  = "Demo_AdamCopy";
		acCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/Demo/shaders/adamCopy.comp";
		acCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamR ); } },
				      { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamG ); } },
				      { 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamB ); } },
				      { 3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamC ); } },
				      { 4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &adamOut, 0 ); } },
				      { 5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( targetDrawImg ); } } };
		pipelines->add( acCfg );

		computeConfig_t asCfg{};
		asCfg.name	  = "Demo_AdamSweep";
		asCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/Demo/shaders/adamSweep.comp";
		asCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, []() { return resource_t(); } },
				      { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, []() { return resource_t(); } } };
		pipelines->add( asCfg );

		computeConfig_t apCfg{};
		apCfg.name	  = "Demo_AdamPresent";
		apCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/Demo/shaders/adamPresent.comp";
		apCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( targetDrawImg ); } } };
		pipelines->add( apCfg );

		win98Window_t bw{};
		bw.id		 = "splatBrowserWin";
		bw.title	 = "Gaussian Splat Browser (../splats/)";
		bw.x		 = 28;
		bw.y		 = 36;
		bw.w		 = 360;
		bw.h		 = 440;
		bw.minW		 = 300;
		bw.minH		 = 320;
		bw.visible	 = false;
		bw.closeable	 = false;
		bw.resizable	 = true;
		bw.dragTitleOnly = true;
		bw.tabs		 = { "Browser", "Render" };
		bw.elements	 = { { "lblMode", "Rendering Mode:", "", win98ElemType_e::LABEL, 1 },
				     { "radSplat", "Gaussian Splats (Full SH)", "splatMode", win98ElemType_e::RADIO, 1, 0, 0, 0, 1, 1 },
				     { "radQuad", "3-Sigma Quads (Full SH)", "splatMode", win98ElemType_e::RADIO, 1, 0, 0, 0, 1, 0 },
				     { "radQuadDC", "3-Sigma Quads (DC Only)", "splatMode", win98ElemType_e::RADIO, 1, 0, 0, 0, 1, 0 },
				     { "radRT", "BVH Raytrace (3-Sigma Ellipsoid)", "splatMode", win98ElemType_e::RADIO, 1, 0, 0, 0, 1, 0 },
				     { "radVol", "BVH Sparse Stochastic + Adam", "splatMode", win98ElemType_e::RADIO, 1, 0, 0, 0, 1, 0 },
				     { "sldRays", "Sparse Rays / Frame", "", win98ElemType_e::SLIDER_INT, 1, 0, 16384.0f, 1024.0f, 262144.0f, 16384 },
				     { "sldDofAp", "Thin-Lens Aperture", "", win98ElemType_e::SLIDER_FLOAT, 1, 0, 0.0f, 0.0f, 0.25f },
				     { "lblFocusDist", "Focus Depth: -- m (BVH Center)", "", win98ElemType_e::LABEL, 1 },
				     { "sldAdamDenoise", "Adam Denoise Mip Depth", "", win98ElemType_e::SLIDER_INT, 1, 0, 1.0f, 0.0f, 4.0f, 1 },
				     { "chkAdamBilinear", "Bilinear Adam Denoise", "", win98ElemType_e::CHECKBOX, 1, 0, 0, 0, 1, 0, 0, 10, true },
				     { "chkBvhCost", "BVH Traversal Cost Heatmap", "", win98ElemType_e::CHECKBOX, 1, 0, 0, 0, 1, 0, 0, 10, false },
				     { "sldMaxSteps", "Heatmap Max Steps", "", win98ElemType_e::SLIDER_INT, 1, 0, 512.0f, 32.0f, 4096.0f, 512 } };
		bw.customDraw	 = [ this ]( win98Manager_t&, textLayer_t* lyr ) { drawBrowserContent( lyr ); };
		gui->addWindow( std::move( bw ) );
	}
	void setOpen( bool isOpen ) {
		open = isOpen;
		if ( auto* w = gui->getWindow( "splatBrowserWin" ) ) w->visible = isOpen;
	}
	void update( float, const inputHandler_t& input, bool consoleOpen, bool blockInput ) {
		auto* w = gui->getWindow( "splatBrowserWin" );
		if ( !w || !open || consoleOpen ) return;
		ivec2 mp = input.getMousePos();
		int lmb = input.getState4( MOUSE_BUTTON_LEFT ), rmb = input.getState4( MOUSE_BUTTON_RIGHT );
		auto inBox   = [ & ]( glm::ivec4 b ) { return mp.x >= b.x && mp.x < b.x + b.z && mp.y >= b.y && mp.y < b.y + b.w; };
		int listRows = std::max( 3, ( w->h - 228 ) / 16 );
		glm::ivec4 listBox{ w->x + 12, w->y + 70, w->w - 24, listRows * 16 + 4 };
		int btnRow = std::max( 10, ( w->h - 44 ) / 16 );
		int btnY   = w->y + 8 + btnRow * 16 - 4;
		int btnW   = ( w->w - 30 ) / 2;
		glm::ivec4 loadBtn{ w->x + 12, btnY, btnW, 24 };
		glm::ivec4 rescanBtn{ loadBtn.x + btnW + 6, btnY, btnW, 24 };
		if ( w->activeTab == 0 && lmb == KEYSTATE_RISING && !blockInput ) {
			if ( inBox( listBox ) && !entries.empty() ) {
				int row = ( mp.y - ( w->y + 72 ) ) / 16;
				if ( row >= 0 && row < std::min( listRows, int( entries.size() ) ) ) selectedIdx = row;
				return;
			}
			if ( inBox( loadBtn ) && !entries.empty() ) {
				loadEntry( selectedIdx );
				return;
			}
			if ( inBox( rescanBtn ) ) {
				scanSplatsFolder();
				return;
			}
		}
		if ( !blockInput && !inBox( { w->x, w->y, w->w, w->h } ) ) {
			if ( lmb == KEYSTATE_ON && !input.shiftHeld() ) {
				vec2 md = input.getMouseDelta();
				orbitYaw += md.x * 0.007f;
				orbitPitch = std::clamp( orbitPitch + md.y * 0.007f, -1.48f, 1.48f );
			}
			if ( rmb == KEYSTATE_ON ) {
				vec2 md		= input.getMouseDelta();
				glm::vec3 fwd	= glm::normalize( glm::vec3( std::cos( orbitPitch ) * std::sin( orbitYaw ), std::sin( orbitPitch ),
									     std::cos( orbitPitch ) * std::cos( orbitYaw ) ) );
				glm::vec3 right = glm::normalize( glm::cross( glm::vec3( 0, -1, 0 ), fwd ) );
				orbitTarget += ( -right * md.x + glm::cross( fwd, right ) * md.y ) * ( orbitDistance * 0.0015f );
			}
			float wy = input.getMouseWheel().y;
			if ( wy != 0.0f ) orbitDistance = std::clamp( orbitDistance * std::pow( 0.88f, wy ), 0.05f, radius * 20.0f );
			if ( lmb == KEYSTATE_RISING && input.shiftHeld() && !splats.empty() && bvhNodeCount > 0 && cpuBvh.bvhNode && targetDrawImg ) {
				float sw = float( std::max( 1u, targetDrawImg->extent.width ) ),
				      sh = float( std::max( 1u, targetDrawImg->extent.height ) );
				glm::vec2 ndc( ( float( mp.x ) + 0.5f ) / sw * 2.0f - 1.0f, ( float( mp.y ) + 0.5f ) / sh * 2.0f - 1.0f );
				glm::vec3 camPos = orbitTarget + glm::vec3( std::cos( orbitPitch ) * std::sin( orbitYaw ), std::sin( orbitPitch ),
									    std::cos( orbitPitch ) * std::cos( orbitYaw ) ) *
								     orbitDistance;
				glm::mat4 proj = glm::perspectiveRH_ZO( glm::radians( fovDeg ), sw / sh, 0.02f, std::max( 50.0f, radius * 25.0f ) );
				proj[ 1 ][ 1 ] *= -1.0f;
				glm::mat4 view	= glm::lookAt( camPos, orbitTarget, { 0, -1, 0 } );
				glm::vec4 pFar	= glm::inverse( proj * view ) * glm::vec4( ndc, 0.5f, 1.0f );
				glm::vec3 rd	= glm::normalize( glm::vec3( pFar ) / pFar.w - camPos );
				glm::vec3 invRd = 1.0f / glm::vec3( std::abs( rd.x ) > 1e-7f ? rd.x : 1e-7f, std::abs( rd.y ) > 1e-7f ? rd.y : 1e-7f,
								    std::abs( rd.z ) > 1e-7f ? rd.z : 1e-7f );
				float bestT = 1e20f;
				uint32_t stk[ 128 ];
				int sp	    = 0;
				uint32_t ni = 0u;
				while ( true ) {
					const auto& nd = cpuBvh.bvhNode[ ni ];
					if ( nd.isLeaf() ) {
						for ( uint32_t k = 0; k < nd.triCount; ++k ) {
							const auto& s = splats[ cpuBvh.primIdx[ nd.leftFirst + k ] ];
							if ( 1.0f / ( 1.0f + std::exp( -s.centroidOpacity.a ) ) < 0.05f ) continue;
							glm::vec3 invR =
							    1.0f / glm::max( glm::vec3( 1e-5f ),
									     3.0f * glm::exp( glm::clamp( glm::vec3( s.scale ), glm::vec3( -12.0f ),
													  glm::vec3( 4.0f ) ) ) );
							glm::mat3 Rt = glm::transpose( glm::mat3_cast(
							    glm::normalize( glm::quat( s.rotation.x, s.rotation.y, s.rotation.z, s.rotation.w ) ) ) );
							glm::vec3 oL = ( Rt * ( camPos - glm::vec3( s.centroidOpacity ) ) ) * invR,
								  dL = ( Rt * rd ) * invR;
							float a = glm::dot( dL, dL ), b = glm::dot( oL, dL ), tC = -b / a,
							      d2 = glm::dot( oL + tC * dL, oL + tC * dL );
							if ( d2 <= 1.0f ) {
								float t = tC - std::sqrt( std::max( 0.0f, ( 1.0f - d2 ) / a ) );
								if ( t > 0.02f && t < bestT ) bestT = t;
							}
						}
						if ( sp <= 0 ) break;
						ni = stk[ --sp ];
						continue;
					}
					auto hitBox = [ & ]( uint32_t ci ) {
						const auto& cn = cpuBvh.bvhNode[ ci ];
						glm::vec3 t0   = ( glm::vec3( cn.aabbMin.x, cn.aabbMin.y, cn.aabbMin.z ) - camPos ) * invRd;
						glm::vec3 t1   = ( glm::vec3( cn.aabbMax.x, cn.aabbMax.y, cn.aabbMax.z ) - camPos ) * invRd;
						glm::vec3 mn = glm::min( t0, t1 ), mx = glm::max( t0, t1 );
						float tN = std::max( { mn.x, mn.y, mn.z, 0.0f } ), tF = std::min( { mx.x, mx.y, mx.z, bestT } );
						return ( tF >= tN ) ? tN : 1e30f;
					};
					uint32_t l = nd.leftFirst, r = l + 1u;
					float dL = hitBox( l ), dR = hitBox( r );
					if ( dL < 1e29f && dR < 1e29f ) {
						if ( sp < 127 ) stk[ sp++ ] = ( dL <= dR ) ? r : l;
						ni = ( dL <= dR ) ? l : r;
					} else if ( dL < 1e29f )
						ni = l;
					else if ( dR < 1e29f )
						ni = r;
					else {
						if ( sp <= 0 ) break;
						ni = stk[ --sp ];
					}
				}
				if ( bestT < 1e19f ) {
					customFocusDist	  = bestT;
					focusResetPending = true;
					VIOLET_LOG( "DoF focus distance: {:.3f}", customFocusDist );
				}
			}
			if ( input.getState4( KEY_R ) == KEYSTATE_RISING ) {
				orbitTarget	= center;
				orbitDistance	= radius * 2.2f;
				orbitYaw	= 0.35f;
				orbitPitch	= 0.25f;
				customFocusDist = -1.0f;
			}
		}
	}
	void drawBrowserContent( textLayer_t* lyr ) {
		auto* w = gui->getWindow( "splatBrowserWin" );
		if ( !w || !open || w->activeTab != 0 ) return;
		const glm::vec4 face{ 0.753f, 0.753f, 0.753f, 1.0f }, white{ 1.0f }, navy{ 0.0f, 0.0f, 0.50f, 1.0f };
		int listRows = std::max( 3, ( w->h - 228 ) / 16 );
		glm::ivec4 listBox{ w->x + 12, w->y + 70, w->w - 24, listRows * 16 + 4 };
		int btnRow = std::max( 10, ( w->h - 44 ) / 16 );
		int btnY = w->y + 8 + btnRow * 16 - 4, btnW = ( w->w - 30 ) / 2;
		int statsY = listBox.y + listBox.w + 8;
		glm::ivec4 statsBox{ w->x + 12, statsY, w->w - 24, std::max( 72, btnY - statsY - 8 ) };
		glm::ivec4 loadBtn{ w->x + 12, btnY, btnW, 24 }, rescanBtn{ w->x + 12 + btnW + 6, btnY, btnW, 24 };
		gui->pushQuad( float( listBox.x ), float( listBox.y ), float( listBox.z ), float( listBox.w ), white, 2u, w->basePickId + 10u );
		for ( int i = 0; i < std::min( listRows, int( entries.size() ) ); ++i )
			if ( i == selectedIdx )
				gui->pushQuad( float( listBox.x + 2 ), float( w->y + 72 + i * 16 ), float( listBox.z - 4 ), 16.0f, navy, 0u,
					       w->basePickId + 11u );
		gui->pushQuad( float( statsBox.x ), float( statsBox.y ), float( statsBox.z ), float( statsBox.w ), face, 2u, w->basePickId + 12u );
		gui->pushQuad( float( loadBtn.x ), float( loadBtn.y ), float( loadBtn.z ), float( loadBtn.w ), face, 1u, w->basePickId + 13u );
		gui->pushQuad( float( rescanBtn.x ), float( rescanBtn.y ), float( rescanBtn.z ), float( rescanBtn.w ), face, 1u,
			       w->basePickId + 14u );
		if ( lyr ) {
			lyr->offsetPx	= { w->x + 8, w->y + 8 };
			lyr->clipRectPx = { w->x + 2, w->y + 2, w->x + w->w - 2, w->y + w->h - 2 };
			auto putCell	= [ & ]( int col, int row, const std::string& s, glm::ivec3 c ) {
				   if ( col >= 0 && row >= 0 ) lyr->writeString( { uint32_t( col ), uint32_t( row ) }, s, c );
			};
			int maxC = std::max( 8, ( listBox.z - 16 ) / 8 );
			for ( int i = 0; i < std::min( listRows, int( entries.size() ) ); ++i ) {
				std::string txt = ( ( i == loadedIdx ? "* " : "  " ) + entries[ i ].folderName ).substr( 0, size_t( maxC ) );
				putCell( 1, 4 + i, txt, i == selectedIdx ? glm::ivec3{ 255, 255, 255 } : glm::ivec3{ 12, 12, 12 } );
			}
			int statRow = 4 + listRows + 1;
			if ( !entries.empty() && selectedIdx < int( entries.size() ) ) {
				putCell( 1, statRow, fmt::format( "Folder : {}", entries[ selectedIdx ].folderName ).substr( 0, size_t( maxC ) ),
					 { 12, 12, 12 } );
				putCell( 1, statRow + 1, fmt::format( "PLY Sz : {:.2f} MB", double( entries[ selectedIdx ].fileBytes ) / 1048576.0 ),
					 { 12, 12, 12 } );
			}
			putCell( 1, statRow + 2,
				 ( loadedIdx >= 0 ? fmt::format( "Splats : {} (SH deg {})", splats.size(), shDegree ) : status )
				     .substr( 0, size_t( maxC ) ),
				 { 10, 40, 110 } );
			if ( loadedIdx >= 0 )
				putCell( 1, statRow + 3, fmt::format( "Radius : {:.2f} | LMB:Orbit RMB:Pan", radius ).substr( 0, size_t( maxC ) ),
					 { 45, 45, 45 } );

			auto putBtn = [ & ]( glm::ivec4 b, const std::string& lbl ) {
				int col = std::max( 0, ( b.x + ( b.z - int( lbl.size() ) * 8 ) / 2 - ( w->x + 8 ) ) / 8 );
				putCell( col, btnRow, lbl, { 12, 12, 12 } );
			};
			putBtn( loadBtn, "Load Model" );
			putBtn( rescanBtn, "Rescan Dir" );
		}
	}
	void render( VkCommandBuffer cmd, descriptorAllocator_t& alloc, VkExtent2D ext, uint32_t seed, uint32_t frame ) {
		if ( splats.empty() || !splatsBuffer.buffer || !indicesBuffer.buffer ) return;
		auto* pipe = pipelines->get( "Demo_GaussianSplats" );
		if ( !pipe ) return;
		glm::vec3 camPos = orbitTarget + glm::vec3( std::cos( orbitPitch ) * std::sin( orbitYaw ), std::sin( orbitPitch ),
							    std::cos( orbitPitch ) * std::cos( orbitYaw ) ) *
						     orbitDistance;
		glm::mat4 proj =
		    glm::perspectiveRH_ZO( glm::radians( fovDeg ), float( std::max( 1u, ext.width ) ) / float( std::max( 1u, ext.height ) ), 0.02f,
					   std::max( 50.0f, radius * 25.0f ) );
		proj[ 1 ][ 1 ] *= -1.0f;
		glm::mat4 view = glm::lookAt( camPos, orbitTarget, { 0, -1, 0 } );
		splatsGpuConfig_t cfg{ uint32_t( calcOrder( glm::normalize( orbitTarget - camPos ) ) ),
				       uint32_t( splats.size() ),
				       0,
				       0,
				       view,
				       proj,
				       glm::inverse( proj * view ),
				       { int( ext.width ), int( ext.height ) },
				       0.0f,
				       2.8f,
				       glm::vec4( camPos, 1.0f ) };
		std::memcpy( configBuffer.info.pMappedData, &cfg, sizeof( splatsGpuConfig_t ) );
		uint32_t mode = 0u;
		if ( gui->getInt( "splatBrowserWin", "radQuad" ) )
			mode = 1u;
		else if ( gui->getInt( "splatBrowserWin", "radQuadDC" ) )
			mode = 2u;
		else if ( gui->getInt( "splatBrowserWin", "radRT" ) )
			mode = 3u;
		else if ( gui->getInt( "splatBrowserWin", "radVol" ) )
			mode = 4u;
		float apertureRadius = ( mode == 4u ) ? gui->getFloat( "splatBrowserWin", "sldDofAp" ) : 0.0f;

		float focDist	   = ( customFocusDist > 0.0f ) ? customFocusDist : std::max( 0.05f, glm::length( center - camPos ) );
		cfg.renderMode	   = mode;
		cfg.opacityCutoff  = 0.0f;
		cfg.apertureRadius = apertureRadius;
		cfg.focusDistance  = focDist;
		if ( auto* focusLabel = gui->findElem( "splatBrowserWin", "lblFocusDist" ) )
			focusLabel->label =
			    fmt::format( "Focus Depth: {:.2f} m ({})", focDist, ( customFocusDist > 0.0f ) ? "Shift+Click" : "BVH Center" );
		std::memcpy( configBuffer.info.pMappedData, &cfg, sizeof( splatsGpuConfig_t ) );

		if ( mode == 3u || mode == 4u ) {
			auto* rtPipe = pipelines->get( "Demo_GaussianSplatsRT" );
			if ( rtPipe && bvhNodeBuffer.buffer && sortedSplatsBuffer.buffer ) {
				int budget     = std::max( 256, gui->getInt( "splatBrowserWin", "sldRays" ) );
				bool needReset = ( view != prevCamView || focusResetPending || mode != prevRenderMode || budget != prevRayBudget ||
						   apertureRadius != prevAperture || adamW != ext.width || adamH != ext.height );
				if ( adamW != ext.width || adamH != ext.height ) {
					vkDeviceWaitIdle( vkCtx->device );
					if ( adamTexId != bindless::INVALID_HANDLE && bindlessRef ) {
						bindlessRef->unregisterSampledImage( adamTexId );
						adamTexId = bindless::INVALID_HANDLE;
					}
					for ( auto* im : { &adamR, &adamG, &adamB, &adamC, &adamOut } )
						if ( im->image ) {
							vkCtx->destroyImage( *im );
							*im = {};
						}
					adamW	     = ext.width;
					adamH	     = ext.height;
					uint32_t pot = 1u;
					while ( pot < std::max( adamW, adamH ) )
						pot <<= 1u;
					adamR	= vkCtx->createImage( { adamW, adamH, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT, "AdamR" );
					adamG	= vkCtx->createImage( { adamW, adamH, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT, "AdamG" );
					adamB	= vkCtx->createImage( { adamW, adamH, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT, "AdamB" );
					adamC	= vkCtx->createImage( { adamW, adamH, 1 }, VK_FORMAT_R32_UINT, VK_IMAGE_USAGE_STORAGE_BIT, "AdamC" );
					adamOut = vkCtx->createImage( { pot, pot, 1 }, VK_FORMAT_R32G32B32A32_SFLOAT,
								      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "AdamOut", true );
					if ( bindlessRef )
						adamTexId = bindlessRef->registerSampledImage( adamOut.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
				}
				vk::transitionImage( cmd, *targetDrawImg, VK_IMAGE_LAYOUT_GENERAL );
				rtPipe->descriptors[ 1 ].size = size_t( bvhNodeCount ) * sizeof( tinybvh::BVH::BVHNode );
				rtPipe->descriptors[ 2 ].size = splats.size() * sizeof( gaussianSplatPacked_t );
				if ( mode == 4u ) {
					auto* copyPipe	  = pipelines->get( "Demo_AdamCopy" );
					auto* sweepPipe	  = pipelines->get( "Demo_AdamSweep" );
					auto* presentPipe = pipelines->get( "Demo_AdamPresent" );
					uint32_t szPack	  = ( adamW & 0xFFFFu ) | ( ( adamH & 0xFFFFu ) << 16u );
					if ( needReset && copyPipe ) {
						prevCamView		       = view;
						focusResetPending	       = false;
						prevRenderMode		       = mode;
						prevRayBudget		       = budget;
						prevAperture		       = apertureRadius;
						totalSparseRays		       = 0;
						copyPipe->pushConstants.param0 = 1u;
						copyPipe->pushConstants.param1 = szPack;
						copyPipe->computeCfg.dispatch  = [ w = adamOut.extent.width ]( VkCommandBuffer c ) {
							 vkCmdDispatch( c, ( w + 15u ) / 16u, ( w + 15u ) / 16u, 1u );
						};
						copyPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
					}
					rtPipe->computeCfg.dispatch = [ n = uint32_t( budget ) ]( VkCommandBuffer c ) {
						vkCmdDispatch( c, ( n + 255u ) / 256u, 1u, 1u );
					};
					rtPipe->pushConstants.param0 =
					    uint32_t( gui->getInt( "splatBrowserWin", "chkBvhCost" ) ) | ( uint32_t( budget ) << 1u );
					rtPipe->pushConstants.param1 = uint32_t( std::max( 1, gui->getInt( "splatBrowserWin", "sldMaxSteps" ) ) );
					rtPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
					totalSparseRays += uint64_t( budget );
					bool fullCov	       = ( totalSparseRays >= uint64_t( double( adamW ) * double( adamH ) * 4.61 ) );
					uint32_t denoiseLevels = uint32_t( std::clamp( gui->getInt( "splatBrowserWin", "sldAdamDenoise" ), 0, 4 ) );
					uint32_t maxPyramidMip = ( adamOut.numMips > 0u ) ? ( adamOut.numMips - 1u ) : 0u;
					uint32_t minMip	       = std::min( denoiseLevels, maxPyramidMip );
					uint32_t activeMips    = fullCov ? minMip : maxPyramidMip;
					uint32_t startMip      = minMip;

					if ( copyPipe ) {
						copyPipe->pushConstants.param0 = ( fullCov && activeMips == 0u ) ? 2u : 0u;
						copyPipe->pushConstants.param1 = szPack;
						copyPipe->computeCfg.dispatch  = [ width = adamOut.extent.width ]( VkCommandBuffer cmdBuf ) {
							 vkCmdDispatch( cmdBuf, ( width + 15u ) / 16u, ( width + 15u ) / 16u, 1u );
						};
						copyPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
					}
					if ( ( !fullCov || activeMips > 0u ) && sweepPipe && presentPipe ) {
						uint32_t mipWidth = adamOut.extent.width;
						for ( uint32_t mip = 0; mip < activeMips; ++mip ) {
							vk::syncImage( cmd, adamOut, VK_IMAGE_LAYOUT_GENERAL );
							sweepPipe->descriptors[ 0 ].get = [ this, mip ]() { return resource_t( &adamOut, mip ); };
							sweepPipe->descriptors[ 1 ].get = [ this, mip ]() {
								return resource_t( &adamOut, mip + 1u );
							};
							sweepPipe->computeCfg.dispatch =
							    [ dim = std::max( 1u, mipWidth / 2u ) ]( VkCommandBuffer cmdBuf ) {
								    vkCmdDispatch( cmdBuf, ( dim + 15u ) / 16u, ( dim + 15u ) / 16u, 1u );
							    };
							sweepPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
							mipWidth /= 2u;
						}
						VkImageMemoryBarrier2 sampleBarrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
						sampleBarrier.srcStageMask     = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
						sampleBarrier.srcAccessMask    = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
						sampleBarrier.dstStageMask     = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
						sampleBarrier.dstAccessMask    = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
						sampleBarrier.oldLayout	       = VK_IMAGE_LAYOUT_GENERAL;
						sampleBarrier.newLayout	       = VK_IMAGE_LAYOUT_GENERAL;
						sampleBarrier.image	       = adamOut.image;
						sampleBarrier.subresourceRange = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
						VkDependencyInfo barrierDep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
						barrierDep.imageMemoryBarrierCount = 1;
						barrierDep.pImageMemoryBarriers	   = &sampleBarrier;
						vkCmdPipelineBarrier2( cmd, &barrierDep );

						uint32_t bilinearBit = uint32_t( gui->getInt( "splatBrowserWin", "chkAdamBilinear" ) != 0 );
						presentPipe->pushConstants.param0 =
						    ( adamTexId & 0xFFFFu ) | ( ( startMip & 0xFFu ) << 16u ) | ( bilinearBit << 24u );
						presentPipe->pushConstants.param1 = szPack;
						presentPipe->computeCfg.dispatch  = [ ext ]( VkCommandBuffer cmdBuf ) {
							 vkCmdDispatch( cmdBuf, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1u );
						};
						presentPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
					}
				} else {
					rtPipe->computeCfg.dispatch = [ ext ]( VkCommandBuffer c ) {
						vkCmdDispatch( c, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1u );
					};
					rtPipe->pushConstants.param0 = uint32_t( gui->getInt( "splatBrowserWin", "chkBvhCost" ) );
					rtPipe->pushConstants.param1 = uint32_t( std::max( 1, gui->getInt( "splatBrowserWin", "sldMaxSteps" ) ) );
					rtPipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
				}
			}
			return;
		}
		pipe->descriptors[ 0 ].size = indices.size() * sizeof( uint32_t );
		pipe->descriptors[ 1 ].size = splats.size() * sizeof( gaussianSplatPacked_t );
		pipe->rasterCfg.dispatch    = [ n = uint32_t( splats.size() ) * 6u ]( VkCommandBuffer c ) { vkCmdDraw( c, n, 1, 0, 0 ); };
		pipe->invoke( cmd, vkCtx->device, alloc, seed, frame );
	}
	void shutdown() {
		unloadScene();
		for ( auto* im : { &adamR, &adamG, &adamB, &adamC, &adamOut } )
			if ( vkCtx && im->image ) {
				vkCtx->destroyImage( *im );
				*im = {};
			}
		if ( vkCtx && configBuffer.buffer ) {
			vkCtx->destroyBuffer( configBuffer );
			configBuffer = {};
		}
	}
};
#endif
