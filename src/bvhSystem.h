// =============================================================================
// bvhSystem.h - TinyBVH Custom-Primitive Acceleration Structure & GPU Upload
//   - Wraps tinybvh::BVH (32-byte BVHNode) with FRAME_OVERLAP ring buffers
//   - Supports analytic leaf primitives: Sphere, Spherical Cap, Capsule,
//     Capped Cone, and Bindless Texture-Masked Planar Quads
//   - Interoperates directly with sphereRenderer_t and capsuleRenderer_t
// =============================================================================
#ifndef BVHSYSTEM_H
#define BVHSYSTEM_H

#include "capsuleRenderer.h"
#include "consoleUI.h"
#include "sphereRenderer.h"
#include "vk/bindlessTypes.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>
#include <span>
#include <tiny_bvh.h>
#include <vector>

enum class bvhPrimType_e : uint32_t { SPHERE = 0u, SPHERICAL_CAP = 1u, CAPSULE = 2u, CAPPED_CONE = 3u, TEXTURED_QUAD = 4u, DISK = 5u, POM_QUAD = 6u, TRIANGLE = 7u };

// 64-byte std430 GPU primitive payload (reordered to match tinybvh::BVH::primIdx)
struct alignas( 16 ) bvhPrimitive_t {
	glm::vec4 p0;	 // Sphere/Cap: center.xyz, radius | Capsule/Cone: ptA.xyz, rA | Quad: center.xyz, halfU
	glm::vec4 p1;	 // Cap: axis.xyz, cosHalfAngle | Capsule/Cone: ptB.xyz, rB | Quad: uAxis.xyz, halfV
	glm::vec4 p2;	 // Quad: vAxis.xyz, alphaCutoff | Others: auxiliary params
	glm::vec4 color; // rgb = albedo/tint, w = uintBitsToFloat( (texId << 16) | (geomId << 4) | type )

	static uint32_t packMeta( bvhPrimType_e type, uint32_t geomId, uint32_t texId = 0xFFFFu ) { return ( uint32_t( type ) & 0xFu ) | ( ( geomId & 0xFFFu ) << 4u ) | ( ( texId & 0xFFFFu ) << 16u ); }

	static float encodeMeta( bvhPrimType_e type, uint32_t geomId, uint32_t texId = 0xFFFFu ) {
		uint32_t m = packMeta( type, geomId, texId );
		float f = 0.0f;
		std::memcpy( &f, &m, sizeof( uint32_t ) );
		return f;
	}

	static bvhPrimitive_t makeSphere( glm::vec3 center, float radius, glm::vec3 rgb, uint32_t geomId ) { return { glm::vec4( center, radius ), glm::vec4( 0.0f ), glm::vec4( 0.0f ), glm::vec4( rgb, encodeMeta( bvhPrimType_e::SPHERE, geomId ) ) }; }

	static bvhPrimitive_t makeSphericalCap( glm::vec3 center, float radius, glm::vec3 axis, float halfAngleRad, glm::vec3 rgb, uint32_t geomId ) {
		glm::vec3 n = glm::normalize( axis );
		return { glm::vec4( center, radius ), glm::vec4( n, std::cos( halfAngleRad ) ), glm::vec4( 0.0f ), glm::vec4( rgb, encodeMeta( bvhPrimType_e::SPHERICAL_CAP, geomId ) ) };
	}

	static bvhPrimitive_t makeCapsule( glm::vec3 ptA, glm::vec3 ptB, float radius, glm::vec3 rgb, uint32_t geomId ) { return { glm::vec4( ptA, radius ), glm::vec4( ptB, radius ), glm::vec4( 0.0f ), glm::vec4( rgb, encodeMeta( bvhPrimType_e::CAPSULE, geomId ) ) }; }

	static bvhPrimitive_t makeCappedCone( glm::vec3 ptA, float rA, glm::vec3 ptB, float rB, glm::vec3 rgb, uint32_t geomId ) { return { glm::vec4( ptA, rA ), glm::vec4( ptB, rB ), glm::vec4( 0.0f ), glm::vec4( rgb, encodeMeta( bvhPrimType_e::CAPPED_CONE, geomId ) ) }; }

	static bvhPrimitive_t makeTexturedQuad( glm::vec3 center, glm::vec3 uDir, float halfU, glm::vec3 vDir, float halfV, uint32_t texId, glm::vec3 tint = glm::vec3( 1.0f ), uint32_t geomId = 0u, float alphaCutoff = 0.25f ) {
		glm::vec3 u = glm::normalize( uDir );
		glm::vec3 v = glm::normalize( vDir - u * glm::dot( vDir, u ) );
		return { glm::vec4( center, halfU ), glm::vec4( u, halfV ), glm::vec4( v, alphaCutoff ), glm::vec4( tint, encodeMeta( bvhPrimType_e::TEXTURED_QUAD, geomId, texId ) ) };
	}

	static bvhPrimitive_t makePomQuad( glm::vec3 center, glm::vec3 uDir, float halfU, glm::vec3 vDir, float halfV, glm::vec3 tint = glm::vec3( 1.0f ), uint32_t geomId = 0u, float pomDepth = 0.04f, uint32_t texId = 0xFFFFu ) {
		glm::vec3 u = glm::normalize( uDir );
		glm::vec3 v = glm::normalize( vDir - u * glm::dot( vDir, u ) );
		return { glm::vec4( center, halfU ), glm::vec4( u, halfV ), glm::vec4( v, pomDepth ), glm::vec4( tint, encodeMeta( bvhPrimType_e::POM_QUAD, geomId, texId ) ) };
	}

	static bvhPrimitive_t makeTriangle( glm::vec3 v0, glm::vec3 v1, glm::vec3 v2, glm::vec2 uv0, glm::vec2 uv1, glm::vec2 uv2, glm::vec3 tint, uint32_t geomId, uint32_t texId = 0xFFFFu ) {
		uint32_t h0 = glm::packHalf2x16( uv0 ), h1 = glm::packHalf2x16( uv1 ), h2 = glm::packHalf2x16( uv2 );
		float w0 = 0.0f, w1 = 0.0f, w2 = 0.0f;
		std::memcpy( &w0, &h0, 4 );
		std::memcpy( &w1, &h1, 4 );
		std::memcpy( &w2, &h2, 4 );
		return { glm::vec4( v0, w0 ), glm::vec4( v1, w1 ), glm::vec4( v2, w2 ), glm::vec4( tint, encodeMeta( bvhPrimType_e::TRIANGLE, geomId, texId ) ) };
	}
	static bvhPrimitive_t makeDisk( glm::vec3 center, glm::vec3 normal, float radius, glm::vec3 rgb, uint32_t geomId ) {
		glm::vec3 n = glm::normalize( normal );
		return { glm::vec4( center, radius ), glm::vec4( n, 0.0f ), glm::vec4( 0.0f ), glm::vec4( rgb, encodeMeta( bvhPrimType_e::DISK, geomId ) ) };
	}

	bvhPrimType_e getType() const {
		uint32_t m = 0u;
		std::memcpy( &m, &color.w, sizeof( uint32_t ) );
		return bvhPrimType_e( m & 0xFu );
	}

	void computeAABB( tinybvh::bvhvec4& outMin, tinybvh::bvhvec4& outMax ) const {
		glm::vec3 bmin( 0.0f ), bmax( 0.0f );
		switch ( getType() ) {
			case bvhPrimType_e::SPHERE:
			case bvhPrimType_e::SPHERICAL_CAP: {
				glm::vec3 c = glm::vec3( p0 );
				float r = std::abs( p0.w ) + 1e-3f;
				bmin = c - glm::vec3( r );
				bmax = c + glm::vec3( r );
				break;
			}
			case bvhPrimType_e::CAPSULE:
			case bvhPrimType_e::CAPPED_CONE: {
				glm::vec3 a = glm::vec3( p0 );
				glm::vec3 b = glm::vec3( p1 );
				float r = std::max( std::abs( p0.w ), std::abs( p1.w ) ) + 1e-3f;
				bmin = glm::min( a, b ) - glm::vec3( r );
				bmax = glm::max( a, b ) + glm::vec3( r );
				break;
			}
			case bvhPrimType_e::DISK: {
				glm::vec3 c = glm::vec3( p0 );
				glm::vec3 n = glm::vec3( p1 );
				glm::vec3 ext = std::abs( p0.w ) * glm::sqrt( glm::max( glm::vec3( 0.0f ), glm::vec3( 1.0f ) - n * n ) ) + glm::vec3( 2e-3f );
				bmin = c - ext;
				bmax = c + ext;
				break;
			}
			case bvhPrimType_e::POM_QUAD:
			case bvhPrimType_e::TRIANGLE: {
				glm::vec3 v0( p0 ), v1( p1 ), v2( p2 );
				bmin = glm::min( glm::min( v0, v1 ), v2 ) - glm::vec3( 1e-3f );
				bmax = glm::max( glm::max( v0, v1 ), v2 ) + glm::vec3( 1e-3f );
				break;
			}
			case bvhPrimType_e::TEXTURED_QUAD: {
				glm::vec3 c = glm::vec3( p0 );
				glm::vec3 ext = glm::abs( glm::vec3( p1 ) ) * p0.w + glm::abs( glm::vec3( p2 ) ) * p1.w + glm::vec3( 2e-3f );
				bmin = c - ext;
				bmax = c + ext;
				break;
			}
		}
		outMin = tinybvh::bvhvec4( bmin.x, bmin.y, bmin.z, 0.0f );
		outMax = tinybvh::bvhvec4( bmax.x, bmax.y, bmax.z, 0.0f );
	}
};

struct bvhStats_t {
	uint32_t primCount = 0;
	uint32_t nodeCount = 0;
	uint32_t leafCount = 0;
	uint32_t maxDepth = 0;
	float sahCost = 0.0f;
	float buildMs = 0.0f;
};

struct alignas( 16 ) bvhGpuInstance_t {
	glm::mat4 invTransform{ 1.0f };
	glm::vec4 normalMat0{ 1.0f, 0.0f, 0.0f, 0.0f }; // xyz = col0, w = uintBitsToFloat(blasNodeOffset)
	glm::vec4 normalMat1{ 0.0f, 1.0f, 0.0f, 0.0f }; // xyz = col1, w = uintBitsToFloat(blasPrimOffset)
	glm::vec4 normalMat2{ 0.0f, 0.0f, 1.0f, 0.0f }; // xyz = col2, w = 0
};
struct bvhAccel_t {
	static constexpr uint32_t RING_SIZE = FRAME_OVERLAP;
	vulkanContext_t* vkCtx = nullptr;
	tinybvh::BVH cpuBvh;

	std::vector< bvhPrimitive_t > stagedPrims;
	std::vector< bvhPrimitive_t > sortedPrims;
	std::vector< tinybvh::bvhvec4 > aabbScratch;

	allocatedBuffer_t nodeBuffers[ RING_SIZE ]{};
	allocatedBuffer_t primBuffers[ RING_SIZE ]{};
	uint32_t nodeCapacity[ RING_SIZE ]{};
	uint32_t primCapacity[ RING_SIZE ]{};
	uint32_t writeSlot = 0;
	bool isTlas = false;
	allocatedBuffer_t tlasNodeBuf{}, tlasInstBuf{}, blasNodeBuf{}, blasPrimBuf{};
	uint32_t tlasNodeCount = 0, tlasInstCount = 0;
	bvhStats_t stats{};

	VkBuffer activeNodeBuffer() const { return isTlas ? blasNodeBuf.buffer : nodeBuffers[ writeSlot ].buffer; }
	VkBuffer activePrimBuffer() const { return isTlas ? blasPrimBuf.buffer : primBuffers[ writeSlot ].buffer; }

	void init( vulkanContext_t* ctx, uint32_t initialPrims = 256 ) {
		PROFILE_SCOPE( "bvhAccel_t::init" );
		vkCtx = ctx;
		for ( uint32_t s = 0; s < RING_SIZE; ++s ) {
			ensureBuffersForSlot( s, std::max( 16u, initialPrims ) * 2u, std::max( 16u, initialPrims ) );
		}
	}

	void clear() { stagedPrims.clear(); }

	void addPrimitive( const bvhPrimitive_t& prim ) { stagedPrims.push_back( prim ); }

	void ingestSpheres( std::span< const spherePoint_t > pts, uint32_t baseGeomId = 100u ) {
		for ( size_t i = 0; i < pts.size(); ++i ) {
			if ( pts[ i ].posRadius.w <= 0.0f ) continue;
			stagedPrims.push_back( bvhPrimitive_t::makeSphere( glm::vec3( pts[ i ].posRadius ), pts[ i ].posRadius.w, glm::vec3( pts[ i ].colorAlpha ), baseGeomId + uint32_t( i ) ) );
		}
	}

	void ingestCapsules( std::span< const capsuleParam_t > caps, uint32_t baseGeomId = 200u ) {
		for ( size_t i = 0; i < caps.size(); ++i ) {
			float rA = caps[ i ].aRadius.w;
			float rB = std::max( 0.0f, caps[ i ].colorAlpha.a );
			if ( std::abs( rA - rB ) < 1e-5f ) {
				stagedPrims.push_back( bvhPrimitive_t::makeCapsule( glm::vec3( caps[ i ].aRadius ), glm::vec3( caps[ i ].bPick ), rA, glm::vec3( caps[ i ].colorAlpha ), baseGeomId + uint32_t( i ) ) );
			} else {
				stagedPrims.push_back( bvhPrimitive_t::makeCappedCone( glm::vec3( caps[ i ].aRadius ), rA, glm::vec3( caps[ i ].bPick ), rB, glm::vec3( caps[ i ].colorAlpha ), baseGeomId + uint32_t( i ) ) );
			}
		}
	}

	void ensureBuffersForSlot( uint32_t slot, uint32_t reqNodes, uint32_t reqPrims ) {
		if ( !vkCtx ) return;
		if ( reqNodes > nodeCapacity[ slot ] || nodeBuffers[ slot ].buffer == VK_NULL_HANDLE ) {
			uint32_t nc = std::max( 64u, nodeCapacity[ slot ] );
			while ( nc < reqNodes )
				nc *= 2u;
			if ( nodeBuffers[ slot ].buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( nodeBuffers[ slot ] );
			nodeBuffers[ slot ] = vkCtx->createBuffer( size_t( nc ) * sizeof( tinybvh::BVH::BVHNode ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Core_BVH_Nodes" );
			nodeCapacity[ slot ] = nc;
		}
		if ( reqPrims > primCapacity[ slot ] || primBuffers[ slot ].buffer == VK_NULL_HANDLE ) {
			uint32_t pc = std::max( 64u, primCapacity[ slot ] );
			while ( pc < reqPrims )
				pc *= 2u;
			if ( primBuffers[ slot ].buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( primBuffers[ slot ] );
			primBuffers[ slot ] = vkCtx->createBuffer( size_t( pc ) * sizeof( bvhPrimitive_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Core_BVH_Prims" );
			primCapacity[ slot ] = pc;
		}
	}

	void computeTreeMetrics() {
		stats.leafCount = 0;
		stats.maxDepth = 0;
		if ( cpuBvh.usedNodes == 0 || !cpuBvh.bvhNode ) return;
		struct stackItem_t {
			uint32_t idx;
			uint32_t depth;
		};
		std::vector< stackItem_t > stk = { { 0u, 1u } };
		while ( !stk.empty() ) {
			auto [ idx, d ] = stk.back();
			stk.pop_back();
			if ( idx >= cpuBvh.usedNodes ) continue;
			stats.maxDepth = std::max( stats.maxDepth, d );
			const auto& node = cpuBvh.bvhNode[ idx ];
			if ( node.isLeaf() ) {
				stats.leafCount++;
			} else {
				stk.push_back( { node.leftFirst, d + 1u } );
				stk.push_back( { node.leftFirst + 1u, d + 1u } );
			}
		}
	}

	void rebuildAndUpload() {
		PROFILE_SCOPE( "bvhAccel_t::rebuildAndUpload" );
		auto t0 = std::chrono::high_resolution_clock::now();
		uint32_t count = uint32_t( stagedPrims.size() );
		stats.primCount = count;
		if ( count == 0 ) {
			stats.nodeCount = stats.leafCount = stats.maxDepth = 0;
			stats.sahCost = stats.buildMs = 0.0f;
			return;
		}

		aabbScratch.resize( size_t( count ) * 2u );
		for ( uint32_t i = 0; i < count; ++i ) {
			stagedPrims[ i ].computeAABB( aabbScratch[ i * 2u ], aabbScratch[ i * 2u + 1u ] );
		}

		cpuBvh.BuildAABB( aabbScratch.data(), count );

		sortedPrims.resize( count );
		for ( uint32_t i = 0; i < count; ++i ) {
			sortedPrims[ i ] = stagedPrims[ cpuBvh.primIdx[ i ] ];
		}

		stats.nodeCount = cpuBvh.usedNodes;
		stats.sahCost = cpuBvh.SAHCost();
		computeTreeMetrics();

		writeSlot = uint32_t( vkCtx->frameNumber % RING_SIZE );
		ensureBuffersForSlot( writeSlot, cpuBvh.usedNodes, count );
		if ( nodeBuffers[ writeSlot ].info.pMappedData && cpuBvh.bvhNode ) {
			std::memcpy( nodeBuffers[ writeSlot ].info.pMappedData, cpuBvh.bvhNode, size_t( cpuBvh.usedNodes ) * sizeof( tinybvh::BVH::BVHNode ) );
		}
		if ( primBuffers[ writeSlot ].info.pMappedData ) {
			std::memcpy( primBuffers[ writeSlot ].info.pMappedData, sortedPrims.data(), size_t( count ) * sizeof( bvhPrimitive_t ) );
		}
		auto t1 = std::chrono::high_resolution_clock::now();
		stats.buildMs = std::chrono::duration< float, std::milli >( t1 - t0 ).count();
	}
	size_t nodeBytes() const { return isTlas ? ( size_t( std::max( 1u, uint32_t( blasNodeBuf.info.size / 32 ) ) ) * 32 ) : ( size_t( std::max( 1u, stats.nodeCount ) ) * sizeof( tinybvh::BVH::BVHNode ) ); }
	size_t primBytes() const { return isTlas ? ( size_t( std::max( 1u, uint32_t( blasPrimBuf.info.size / 64 ) ) ) * 64 ) : ( size_t( std::max( 1u, stats.primCount ) ) * sizeof( bvhPrimitive_t ) ); }
	void uploadTwoLevel( std::span< const tinybvh::BVH::BVHNode > tlasNodes, std::span< const bvhGpuInstance_t > insts, std::span< const tinybvh::BVH::BVHNode > blasNodes, std::span< const bvhPrimitive_t > blasPrims ) {
		if ( !vkCtx || tlasNodes.empty() || insts.empty() ) return;
		for ( auto* b : { &tlasNodeBuf, &tlasInstBuf, &blasNodeBuf, &blasPrimBuf } ) {
			if ( b->buffer != VK_NULL_HANDLE ) {
				vkCtx->deferDestroyBuffer( *b );
				*b = {};
			}
		}
		tlasNodeBuf = vkCtx->createBuffer( tlasNodes.size_bytes(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "TLAS_Nodes" );
		tlasInstBuf = vkCtx->createBuffer( insts.size_bytes(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "TLAS_Insts" );
		blasNodeBuf = vkCtx->createBuffer( blasNodes.size_bytes(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "BLAS_Nodes" );
		blasPrimBuf = vkCtx->createBuffer( blasPrims.size_bytes(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "BLAS_Prims" );
		std::memcpy( tlasNodeBuf.info.pMappedData, tlasNodes.data(), tlasNodes.size_bytes() );
		std::memcpy( tlasInstBuf.info.pMappedData, insts.data(), insts.size_bytes() );
		std::memcpy( blasNodeBuf.info.pMappedData, blasNodes.data(), blasNodes.size_bytes() );
		std::memcpy( blasPrimBuf.info.pMappedData, blasPrims.data(), blasPrims.size_bytes() );
		tlasNodeCount = uint32_t( tlasNodes.size() );
		tlasInstCount = uint32_t( insts.size() );
		isTlas = true;
	}
	void shutdown() {
		for ( auto* b : { &tlasNodeBuf, &tlasInstBuf, &blasNodeBuf, &blasPrimBuf } ) {
			if ( vkCtx && b->buffer != VK_NULL_HANDLE ) {
				vkCtx->destroyBuffer( *b );
				*b = {};
			}
		}
		for ( uint32_t s = 0; s < RING_SIZE; ++s ) {
			if ( vkCtx && nodeBuffers[ s ].buffer != VK_NULL_HANDLE ) {
				vkCtx->destroyBuffer( nodeBuffers[ s ] );
				nodeBuffers[ s ] = {};
			}
			if ( vkCtx && primBuffers[ s ].buffer != VK_NULL_HANDLE ) {
				vkCtx->destroyBuffer( primBuffers[ s ] );
				primBuffers[ s ] = {};
			}
			nodeCapacity[ s ] = primCapacity[ s ] = 0;
		}
	}
};
#endif