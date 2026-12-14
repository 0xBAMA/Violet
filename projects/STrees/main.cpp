#include "engine.h"
#include "projectRegistry.h"
#include "treeSystem.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <vector>
namespace {

struct gpuParticle_t {
	glm::vec4 posInvMass, prevRadius, velMat, color;
};
struct gpuConstraint_t {
	uint32_t a, b;
	float restLen, breakStrain;
};
struct gpuImpulse_t {
	glm::vec4 segA, segB;
};
struct cameraUBO_t {
	glm::mat4 viewProj;
	glm::vec4 camRight, camUp, eyePos;
};
struct gpuFrag_t {
	glm::ivec4 posSumCount, apq0, apq1, apq2;
	glm::vec4 restCmStiff;
};

struct sTreesApp_t : public engineBase_t {
	static constexpr uint32_t GRID_CELLS   = 96u * 48u * 96u;
	static constexpr uint32_t MAX_PER_CELL = 32u;
	allocatedBuffer_t partBuf{}, gridCntBuf{}, gridCellBuf{}, linkBuf{}, impBuf{}, dPosBuf{}, camBuf{}, fragBuf{}, restBuf{}, treeCapBuf{},
	    treeLeafBuf{}, decayStgBuf{}, plantLinkStgBuf{}, plantReadbackBuf{}, soilReadbackBuf{}, treeNodeBuf{}, grassBuf{}, grassGridBuf{},
	    canopyGridBuf{}, gpuCntBuf{}, soilHBuf{};
	uint32_t gpuTreeNodeCount = 0, lastGrassSeeded = 0;
	uint32_t soilSyncCounter       = 0;
	uint32_t pendingDecayCopyCount = 0, pendingDecayDstOffset = 0;
	uint32_t pendingLinkCopyCount = 0, pendingLinkDstOffset = 0;
	uint32_t maxLinks = 0, plantParticleStart = 0;
	std::vector< int > xpbdPartToNode;
	bool showGround	   = true;
	bool showOverlay   = false;
	int toolMode	   = 0; // 0 = Tree Seed, 1 = Grass Seed, 2 = Apply Force
	bool hoverHitValid = false;
	bool hoverHitRock  = false;
	glm::vec3 hoverHitPos{ 0.0f };
	struct uiBtn_t {
		uint32_t x0, x1;
		int id;
	};
	std::vector< uiBtn_t > uiButtons;
	allocatedBuffer_t overlayBuf{};
	uint32_t ovVertCount = 0;
	VkSampler aoSampler  = VK_NULL_HANDLE;
	treeSystem_t treeSim;
	uint32_t treeCapCount = 0, treeLeafVertCount = 0;
	uint32_t particleCount = 0, maxParticles = 0, linkCount = 0, fragCount = 0;
	float camYaw = 0.65f, camPitch = 0.42f, camDist = 2.05f;
	struct dropWave_t {
		uint32_t startIdx, count;
		float invMass, yShift;
	};
	std::vector< dropWave_t > dropWaves;
	std::vector< gpuParticle_t > cpuPts;
	size_t nextWaveIdx = 0;
	int waveCooldown   = 0;

	void activateNextWave() {
		if ( nextWaveIdx >= dropWaves.size() ) return;
		const auto& w = dropWaves[ nextWaveIdx++ ];
		for ( uint32_t i = 0; i < w.count; ++i ) {
			auto& pt = cpuPts[ w.startIdx + i ];
			pt.posInvMass.y += w.yShift;
			pt.prevRadius.y += w.yShift;
			pt.posInvMass.w = w.invMass;
		}
		size_t byteOff	      = size_t( w.startIdx ) * sizeof( gpuParticle_t );
		size_t byteLen	      = size_t( w.count ) * sizeof( gpuParticle_t );
		allocatedBuffer_t stg = vkCtx.createBuffer( byteLen, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY, "STrees_Wave" );
		std::memcpy( stg.info.pMappedData, cpuPts.data() + w.startIdx, byteLen );
		vkCtx.immediateSubmit( [ & ]( VkCommandBuffer c ) {
			VkBufferCopy cp{ 0, byteOff, byteLen };
			vkCmdCopyBuffer( c, stg.buffer, partBuf.buffer, 1, &cp );
		} );
		vkCtx.destroyBuffer( stg );
	}

	void spawnScene( uint32_t seed ) {
		std::vector< gpuParticle_t > pts;
		std::vector< gpuConstraint_t > links;
		std::vector< glm::vec4 > restInfos;
		std::vector< gpuFrag_t > frags;
		std::mt19937 rng( seed );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );
		float nextBodyId = 2.0f;

		auto spawnChunk = [ & ]( glm::vec3 ctr, glm::vec3 halfExt, float pRad, float invM, glm::vec3 baseCol, float strongBrk, float faultBrk,
					 float rigidStiff, int planesN, int voronoiSeeds, int packingMode ) {
			std::vector< glm::vec4 > planes;
			for ( int pl = 0; pl < planesN; ++pl ) {
				glm::vec3 n = glm::normalize( glm::vec3( u01( rng ) - 0.5f, ( u01( rng ) - 0.5f ) * 1.15f, u01( rng ) - 0.5f ) );
				float d	    = std::abs( n.x ) * halfExt.x + std::abs( n.y ) * halfExt.y + std::abs( n.z ) * halfExt.z;
				planes.push_back( glm::vec4( n, d * ( 0.78f + 0.22f * u01( rng ) ) ) );
			}
			std::vector< glm::vec3 > seeds( voronoiSeeds );
			for ( auto& sd : seeds )
				sd = glm::vec3( u01( rng ) * 2.0f - 1.0f, u01( rng ) * 2.0f - 1.0f, u01( rng ) * 2.0f - 1.0f ) * halfExt * 0.75f;

			float step	  = pRad * 1.72f;
			glm::vec3 sp	  = ( packingMode == 1 )   ? glm::vec3( step, step * 0.8165f, step * 0.8660f )
					    : ( packingMode == 2 ) ? glm::vec3( step, step * 0.5774f, step )
								   : glm::vec3( step );
			glm::ivec3 lim	  = glm::ivec3( glm::ceil( halfExt / sp ) ) + 1;
			uint32_t startIdx = uint32_t( pts.size() );
			uint32_t baseFrag = uint32_t( frags.size() );
			for ( int f = 0; f < voronoiSeeds; ++f )
				frags.push_back( { {}, {}, {}, {}, glm::vec4( 0, 0, 0, rigidStiff ) } );

			std::vector< int > fragIds;
			float bodyTag = nextBodyId++;
			int nx = lim.x * 2 + 1, ny = lim.y * 2 + 1, nz = lim.z * 2 + 1;
			std::vector< int > grid( size_t( nx ) * ny * nz, -1 );
			auto cellId = [ & ]( int ix, int iy, int iz ) {
				return ( size_t( iz + lim.z ) * ny + size_t( iy + lim.y ) ) * nx + size_t( ix + lim.x );
			};

			for ( int iz = -lim.z; iz <= lim.z; ++iz )
				for ( int iy = -lim.y; iy <= lim.y; ++iy )
					for ( int ix = -lim.x; ix <= lim.x; ++ix ) {
						glm::vec3 off( 0.0f );
						if ( packingMode == 1 ) {
							if ( ( iz & 1 ) != 0 ) off.x += 0.5f * sp.x;
							if ( ( iy & 1 ) != 0 ) {
								off.x += 0.5f * sp.x;
								off.z += 0.2887f * step;
							}
						} else if ( packingMode == 2 ) {
							if ( ( iy & 1 ) != 0 ) {
								off.x += 0.5f * sp.x;
								off.z += 0.5f * sp.z;
							}
						}
						glm::vec3 rel = glm::vec3( float( ix ), float( iy ), float( iz ) ) * sp + off +
								glm::vec3( u01( rng ) - 0.5f ) * ( step * 0.12f );
						glm::vec3 nRel = rel / glm::max( halfExt, glm::vec3( 1e-4f ) );
						float lobe =
						    0.84f +
						    0.16f * std::sin( nRel.x * 3.6f + ctr.x * 9.0f ) * std::cos( nRel.y * 3.2f + ctr.z * 7.0f ) +
						    0.12f * std::cos( ( nRel.z - nRel.x ) * 4.1f + ctr.y * 11.0f );
						if ( glm::length( nRel ) > lobe ) continue;
						bool inside = true;
						for ( const auto& pl : planes )
							if ( glm::dot( glm::vec3( pl ), rel ) > pl.w * 0.94f ) {
								inside = false;
								break;
							}
						if ( !inside ) continue;

						int bestF   = 0;
						float bestD = 1e9f;
						for ( int f = 0; f < voronoiSeeds; ++f ) {
							float d = glm::length( rel - seeds[ f ] );
							if ( d < bestD ) {
								bestD = d;
								bestF = f;
							}
						}
						grid[ cellId( ix, iy, iz ) ] = int( pts.size() );
						fragIds.push_back( bestF );
						glm::vec3 p = ctr + rel;
						float shade = 0.88f + 0.22f * u01( rng ) - 0.04f * float( bestF % 3 );
						pts.push_back( { glm::vec4( p, invM ), glm::vec4( p, pRad ), glm::vec4( 0, 0, 0, bodyTag ),
								 glm::vec4( baseCol * shade, 1.0f ) } );
						restInfos.push_back( glm::vec4( rel, float( baseFrag + uint32_t( bestF ) + 1u ) ) );
					}

			// Center restOffsets per Voronoi fragment so sum(q_i) == 0 for fast GPU polar decomposition
			std::vector< glm::vec3 > fSum( voronoiSeeds, glm::vec3( 0.0f ) );
			std::vector< int > fCnt( voronoiSeeds, 0 );
			for ( uint32_t i = startIdx; i < uint32_t( pts.size() ); ++i ) {
				int f = fragIds[ i - startIdx ];
				fSum[ f ] += glm::vec3( restInfos[ i ] );
				fCnt[ f ]++;
			}
			for ( uint32_t i = startIdx; i < uint32_t( pts.size() ); ++i ) {
				int f = fragIds[ i - startIdx ];
				if ( fCnt[ f ] > 0 ) {
					glm::vec3 cRel = glm::vec3( restInfos[ i ] ) - ( fSum[ f ] / float( fCnt[ f ] ) );
					restInfos[ i ] = glm::vec4( cRel, restInfos[ i ].w );
				}
			}

			float maxLinkD = step * 1.48f;
			for ( int iz = -lim.z; iz <= lim.z; ++iz )
				for ( int iy = -lim.y; iy <= lim.y; ++iy )
					for ( int ix = -lim.x; ix <= lim.x; ++ix ) {
						int a = grid[ cellId( ix, iy, iz ) ];
						if ( a < 0 ) continue;
						int axialNeigh = 0;
						for ( int dz = -1; dz <= 1; ++dz )
							for ( int dy = -1; dy <= 1; ++dy )
								for ( int dx = -1; dx <= 1; ++dx ) {
									int jx = ix + dx, jy = iy + dy, jz = iz + dz;
									if ( jx < -lim.x || jx > lim.x || jy < -lim.y || jy > lim.y || jz < -lim.z ||
									     jz > lim.z )
										continue;
									int b = grid[ cellId( jx, jy, jz ) ];
									if ( b < 0 || b == a ) continue;
									if ( std::abs( dx ) + std::abs( dy ) + std::abs( dz ) == 1 ) axialNeigh++;
									float d = glm::distance( glm::vec3( pts[ a ].posInvMass ),
												 glm::vec3( pts[ b ].posInvMass ) );
									if ( d > maxLinkD ) continue;
									if ( b > a ) {
										bool sameFrag = ( fragIds[ size_t( a ) - startIdx ] ==
												  fragIds[ size_t( b ) - startIdx ] );
										links.push_back( { uint32_t( a ), uint32_t( b ), d,
												   sameFrag ? strongBrk : faultBrk } );
									}
								}
						if ( axialNeigh == 6 ) pts[ a ].velMat.w = -bodyTag;
					}
		};

		auto pocketNoise = []( glm::vec3 v ) -> float {
			float n = std::sin( v.x * 5.2f + std::cos( v.z * 4.7f ) ) * 0.45f + std::cos( v.y * 8.5f + v.x * 3.8f ) * 0.35f +
				  std::sin( ( v.x - v.z ) * 7.1f + v.y * 5.4f ) * 0.20f;
			return std::clamp( n * 0.5f + 0.5f, 0.0f, 1.0f );
		};

		// 1. Deep stratified soil matrix (150,000 coarse loam & humus grains, radius 0.0062 - 0.0094 -> ~0.34m base depth)
		for ( int g = 0; g < 95000; ++g ) {
			float gx = ( u01( rng ) - 0.5f ) * 1.64f, gz = ( u01( rng ) - 0.5f ) * 1.64f;
			float hill = 0.14f * std::sin( gx * 2.4f + 0.5f ) * std::cos( gz * 2.1f ) + 0.11f * ( -gx + gz ) * 0.6f;
			float topY = std::clamp( -0.04f + hill, -0.22f, 0.14f );
			glm::vec3 p( gx, -0.36f + u01( rng ) * ( topY + 0.36f ), gz );
			float warp  = ( pocketNoise( p * 1.8f ) - 0.5f ) * 0.14f;
			float hFrac = std::clamp( ( p.y + warp * 0.5f + 0.36f ) / 0.33f, 0.0f, 1.0f );
			float sz    = std::pow( u01( rng ), 1.25f );
			float rad   = 0.0062f + sz * 0.0032f;
			glm::vec3 deepClay( 0.56f, 0.37f, 0.19f ), midLoam( 0.39f, 0.27f, 0.14f ), darkHumus( 0.19f, 0.12f, 0.07f );
			glm::vec3 col = ( hFrac < 0.42f ) ? glm::mix( deepClay, midLoam, hFrac / 0.42f )
							  : glm::mix( midLoam, darkHumus, ( hFrac - 0.42f ) / 0.58f );
			col *= ( 0.88f + 0.24f * u01( rng ) );
			pts.push_back( { glm::vec4( p, 1.0f ), glm::vec4( p, rad ), glm::vec4( 0, 0, 0, 0.0f ), glm::vec4( col, 1.0f ) } );
			restInfos.push_back( glm::vec4( 0.0f ) );
		}

		dropWaves.clear();
		nextWaveIdx  = 0;
		waveCooldown = 1;

		// 2. Clustered natural rock outcrops (3 localized clusters -> leaves ~80% open soil for planting) + fast-settling soil clods
		std::vector< glm::vec3 > rockClusters = {
		    { -0.54f + ( u01( rng ) - 0.5f ) * 0.16f, -0.035f, -0.52f + ( u01( rng ) - 0.5f ) * 0.22f },
		    { -0.60f + ( u01( rng ) - 0.5f ) * 0.16f, -0.035f, -0.26f + ( u01( rng ) - 0.5f ) * 0.16f },
		    { -0.28f + ( u01( rng ) - 0.5f ) * 0.16f, -0.035f, -0.58f + ( u01( rng ) - 0.5f ) * 0.16f } };

		std::vector< glm::vec4 > placedChunks;
		auto tryClusterPlace = [ & ]( glm::vec3 center, float spread, float yBase, float r, glm::vec3& outCtr ) -> bool {
			for ( int tries = 0; tries < 40; ++tries ) {
				float ang  = u01( rng ) * 6.2831853f;
				float dist = std::pow( u01( rng ), 0.65f ) * spread;
				glm::vec3 c( std::clamp( center.x + std::cos( ang ) * dist, -0.72f, 0.72f ), yBase + u01( rng ) * 0.025f,
					     std::clamp( center.z + std::sin( ang ) * dist, -0.72f, 0.72f ) );
				bool ok = true;
				for ( const auto& ps : placedChunks ) {
					if ( glm::distance( c, glm::vec3( ps ) ) < ( r + ps.w ) * 1.12f ) {
						ok = false;
						break;
					}
				}
				if ( ok ) {
					outCtr = c;
					placedChunks.push_back( glm::vec4( c, r ) );
					return true;
				}
			}
			return false;
		};

		// Spawn 24 clustered stones nestled right into the topsoil across the 3 outcrop clusters
		for ( int cl = 0; cl < int( rockClusters.size() ); ++cl ) {
			int stonesInCluster = 8;
			for ( int b = 0; b < stonesInCluster; ++b ) {
				float s = 0.042f + std::pow( u01( rng ), 1.3f ) * 0.038f;
				glm::vec3 ctr( 0.0f );
				if ( !tryClusterPlace( rockClusters[ cl ], 0.24f, -0.045f, s * 1.15f, ctr ) ) continue;
				glm::vec3 ext( s * ( 0.80f + u01( rng ) * 0.50f ), s * ( 0.62f + u01( rng ) * 0.40f ),
					       s * ( 0.80f + u01( rng ) * 0.50f ) );
				int rockKind  = ( cl + b ) % 3;
				glm::vec3 col = ( rockKind == 0 )   ? glm::vec3( 0.50f, 0.49f, 0.48f )
						: ( rockKind == 1 ) ? glm::vec3( 0.60f, 0.51f, 0.38f )
								    : glm::vec3( 0.38f, 0.37f, 0.40f );
				uint32_t st   = uint32_t( pts.size() );
				spawnChunk( ctr, ext, 0.0068f, 0.68f, col, 3.80f, 0.26f, 0.72f, 14, 4, ( cl + b ) % 3 );
				uint32_t cnt = uint32_t( pts.size() ) - st;
			}
		}

		// Spawn 36 soft organic topsoil clods nestled directly on the surface (settle immediately)
		for ( int c = 0; c < 36; ++c ) {
			float s = 0.034f + u01( rng ) * 0.022f;
			glm::vec3 ctr( 0.0f );
			glm::vec3 openCenter( ( u01( rng ) - 0.5f ) * 1.25f, -0.045f, ( u01( rng ) - 0.5f ) * 1.25f );
			if ( !tryClusterPlace( openCenter, 0.12f, -0.048f, s * 1.10f, ctr ) ) continue;
			glm::vec3 col = glm::mix( glm::vec3( 0.24f, 0.16f, 0.08f ), glm::vec3( 0.44f, 0.30f, 0.15f ), u01( rng ) );
			uint32_t st   = uint32_t( pts.size() );
			spawnChunk( ctr, glm::vec3( s, s * 0.72f, s ), 0.0064f, 0.82f, col, 2.40f, 0.18f, 0.92f, 14, 4, c % 3 );
			uint32_t cnt = uint32_t( pts.size() ) - st;
		}
		cpuPts = pts;

		particleCount	   = uint32_t( pts.size() );
		plantParticleStart = particleCount;
		maxParticles	   = particleCount + 16384u;
		xpbdPartToNode.assign( maxParticles, -1 );
		uint32_t rawLinks = uint32_t( links.size() );
		linkCount	  = std::max( 1u, rawLinks );
		maxLinks	  = linkCount + 32768u;
		fragCount	  = std::max( 1u, uint32_t( frags.size() ) );
		if ( links.empty() ) links.push_back( { 0, 0, 0.0f, -1.0f } );
		if ( frags.empty() ) frags.push_back( {} );
		if ( partBuf.buffer ) vkCtx.destroyBuffer( partBuf );
		if ( linkBuf.buffer ) vkCtx.destroyBuffer( linkBuf );
		if ( dPosBuf.buffer ) vkCtx.destroyBuffer( dPosBuf );
		if ( fragBuf.buffer ) vkCtx.destroyBuffer( fragBuf );
		if ( restBuf.buffer ) vkCtx.destroyBuffer( restBuf );
		size_t pBytes = pts.size() * sizeof( gpuParticle_t ), pCapBytes = size_t( maxParticles ) * sizeof( gpuParticle_t ),
		       lBytes = links.size() * sizeof( gpuConstraint_t ), lCapBytes = size_t( maxLinks ) * sizeof( gpuConstraint_t );
		restInfos.resize( maxParticles, glm::vec4( 0.0f ) );
		size_t fBytes = frags.size() * sizeof( gpuFrag_t ), rBytes = restInfos.size() * sizeof( glm::vec4 );
		partBuf = vkCtx.createBuffer(
		    pCapBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		    VMA_MEMORY_USAGE_GPU_ONLY, "STrees_Particles" );
		linkBuf		      = vkCtx.createBuffer( lCapBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
							    VMA_MEMORY_USAGE_GPU_ONLY, "STrees_Links" );
		dPosBuf		      = vkCtx.createBuffer( size_t( maxParticles ) * sizeof( glm::ivec4 ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
							    VMA_MEMORY_USAGE_GPU_ONLY, "STrees_DPos" );
		fragBuf		      = vkCtx.createBuffer( fBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
							    VMA_MEMORY_USAGE_GPU_ONLY, "STrees_Frags" );
		restBuf		      = vkCtx.createBuffer( rBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
							    VMA_MEMORY_USAGE_GPU_ONLY, "STrees_Rest" );
		allocatedBuffer_t stg = vkCtx.createBuffer( pBytes + lBytes + fBytes + rBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
							    VMA_MEMORY_USAGE_CPU_ONLY, "STrees_Stage" );
		uint8_t* dst	      = static_cast< uint8_t* >( stg.info.pMappedData );
		std::memcpy( dst, pts.data(), pBytes );
		std::memcpy( dst + pBytes, links.data(), lBytes );
		std::memcpy( dst + pBytes + lBytes, frags.data(), fBytes );
		std::memcpy( dst + pBytes + lBytes + fBytes, restInfos.data(), rBytes );
		vkCtx.immediateSubmit( [ & ]( VkCommandBuffer c ) {
			VkBufferCopy c0{ 0, 0, pBytes }, c1{ pBytes, 0, lBytes }, c2{ pBytes + lBytes, 0, fBytes },
			    c3{ pBytes + lBytes + fBytes, 0, rBytes };
			vkCmdCopyBuffer( c, stg.buffer, partBuf.buffer, 1, &c0 );
			vkCmdCopyBuffer( c, stg.buffer, linkBuf.buffer, 1, &c1 );
			vkCmdCopyBuffer( c, stg.buffer, fragBuf.buffer, 1, &c2 );
			vkCmdCopyBuffer( c, stg.buffer, restBuf.buffer, 1, &c3 );
		} );
		vkCtx.destroyBuffer( stg );
		if ( auto* sPipe = pipelines.get( "STrees_XPBD" ); sPipe && sPipe->bufferBarriers.size() >= 3 ) {
			sPipe->bufferBarriers[ 0 ].buffer = partBuf.buffer;
			sPipe->bufferBarriers[ 1 ].buffer = linkBuf.buffer;
			sPipe->bufferBarriers[ 2 ].buffer = dPosBuf.buffer;
		}
	}

	void onInit() override {
		gridCntBuf  = vkCtx.createBuffer( GRID_CELLS * sizeof( uint32_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_GPU_ONLY,
						  "STrees_GridCnt" );
		gridCellBuf = vkCtx.createBuffer( GRID_CELLS * MAX_PER_CELL * sizeof( uint32_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
						  VMA_MEMORY_USAGE_GPU_ONLY, "STrees_GridCells" );
		impBuf	    = vkCtx.createBuffer( 64 * sizeof( gpuImpulse_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU,
						  "STrees_Impulses" );
		camBuf =
		    vkCtx.createBuffer( sizeof( cameraUBO_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "STrees_CamUBO" );
		std::memset( impBuf.info.pMappedData, 0, 64 * sizeof( gpuImpulse_t ) );
		spawnScene( 1337u );
		treeSim.clearAll( 1337u );
		for ( uint32_t i = 0; i < particleCount; ++i ) {
			bool isRock = false;
			for ( const auto& w : dropWaves )
				if ( i >= w.startIdx && i < w.startIdx + w.count ) {
					isRock = true;
					break;
				}
			glm::vec3 p = glm::vec3( cpuPts[ i ].posInvMass );
			if ( isRock ) p.y = -0.175f + ( p.y - 0.06f ) * 0.35f;
			treeSim.registerSettledSoil( p, cpuPts[ i ].prevRadius.w, isRock );
		}
		treeCapBuf =
		    vkCtx.createBuffer( 524288 * sizeof( treeCapsuleGPU_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
					VMA_MEMORY_USAGE_GPU_ONLY, "STrees_TreeCaps" );
		treeLeafBuf	= vkCtx.createBuffer( 1048576 * sizeof( treeLeafVertGPU_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
						      VMA_MEMORY_USAGE_GPU_ONLY, "STrees_TreeLeaves" );
		overlayBuf	= vkCtx.createBuffer( 1048576 * sizeof( treeOverlayLineGPU_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
						      VMA_MEMORY_USAGE_CPU_TO_GPU, "STrees_OverlayLines" );
		decayStgBuf	= vkCtx.createBuffer( 4096 * sizeof( gpuParticle_t ), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU,
						      "STrees_DecayStg" );
		plantLinkStgBuf = vkCtx.createBuffer( 8192 * sizeof( gpuConstraint_t ), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU,
						      "STrees_PlantLinkStg" );
		plantReadbackBuf = vkCtx.createBuffer( 16384 * sizeof( gpuParticle_t ), VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU,
						       "STrees_PlantReadback" );
		treeNodeBuf = vkCtx.createBuffer( 131072 * 96, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "STrees_TreeNodes" );
		grassBuf    = vkCtx.createBuffer( 65536 * 32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "STrees_Grass" );
		canopyGridBuf = vkCtx.createBuffer( 64 * 48 * 64 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
						    VMA_MEMORY_USAGE_GPU_ONLY, "STrees_CanopyGrid" );
		grassGridBuf  = vkCtx.createBuffer( 128 * 128 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
						    VMA_MEMORY_USAGE_GPU_ONLY, "STrees_GrassGrid" );
		gpuCntBuf     = vkCtx.createBuffer(
			64, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
			VMA_MEMORY_USAGE_CPU_TO_GPU, "STrees_GpuCnt" );
		std::memset( gpuCntBuf.info.pMappedData, 0, 64 );
		soilHBuf	= vkCtx.createBuffer( 1024 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "STrees_SoilH" );
		soilReadbackBuf = vkCtx.createBuffer( size_t( maxParticles ) * sizeof( gpuParticle_t ), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
						      VMA_MEMORY_USAGE_GPU_TO_CPU, "STrees_SoilReadback" );

		computeConfig_t gCfg{};
		gCfg.name	 = "STrees_Grid";
		gCfg.shaderPath	 = PROJECT_ROOT_DIR "/projects/STrees/shaders/sim_grid.comp";
		gCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( partBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gridCntBuf.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gridCellBuf.buffer ); } } };
		VkBufferMemoryBarrier2 bMem{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
		bMem.srcStageMask   = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		bMem.srcAccessMask  = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
		bMem.dstStageMask   = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
		bMem.dstAccessMask  = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
		bMem.size	    = VK_WHOLE_SIZE;
		auto bGrid	    = bMem;
		bGrid.buffer	    = gridCntBuf.buffer;
		auto bCell	    = bMem;
		bCell.buffer	    = gridCellBuf.buffer;
		gCfg.bufferBarriers = { bGrid, bCell };
		pipelines.add( gCfg );

		computeConfig_t sCfg{};
		sCfg.name	 = "STrees_XPBD";
		sCfg.shaderPath	 = PROJECT_ROOT_DIR "/projects/STrees/shaders/sim_xpbd.comp";
		sCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( partBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gridCntBuf.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gridCellBuf.buffer ); } },
		    { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( linkBuf.buffer ); } },
		    { 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( impBuf.buffer ); } },
		    { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( dPosBuf.buffer ); } },
		    { 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( fragBuf.buffer ); } },
		    { 7, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( restBuf.buffer ); } } };
		auto bPart	    = bMem;
		bPart.buffer	    = partBuf.buffer;
		auto bLink	    = bMem;
		bLink.buffer	    = linkBuf.buffer;
		auto bDPos	    = bMem;
		bDPos.buffer	    = dPosBuf.buffer;
		sCfg.bufferBarriers = { bPart, bLink, bDPos };
		pipelines.add( sCfg );
		computeConfig_t tCfg{};
		tCfg.name	 = "STrees_TreeSim";
		tCfg.shaderPath	 = PROJECT_ROOT_DIR "/projects/STrees/shaders/sim_tree.comp";
		tCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( treeNodeBuf.buffer ); } } };
		VkBufferMemoryBarrier2 bt = bMem;
		bt.buffer		  = treeNodeBuf.buffer;
		tCfg.bufferBarriers	  = { bt };
		pipelines.add( tCfg );
		computeConfig_t grCfg{};
		grCfg.name	  = "STrees_GrassSim";
		grCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/STrees/shaders/sim_grass.comp";
		grCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( grassBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( grassGridBuf.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gpuCntBuf.buffer ); } },
		    { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( soilHBuf.buffer ); } } };
		auto bGr	     = bMem;
		bGr.buffer	     = grassBuf.buffer;
		auto bCn	     = bMem;
		bCn.buffer	     = gpuCntBuf.buffer;
		grCfg.bufferBarriers = { bGr, bCn };
		pipelines.add( grCfg );
		computeConfig_t gnCfg{};
		gnCfg.name	  = "STrees_TreeGen";
		gnCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/STrees/shaders/gen_tree_geom.comp";
		gnCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( treeNodeBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( grassBuf.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( treeCapBuf.buffer ); } },
		    { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( treeLeafBuf.buffer ); } },
		    { 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gpuCntBuf.buffer ); } },
		    { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( canopyGridBuf.buffer ); } } };
		auto bTc	     = bMem;
		bTc.buffer	     = treeCapBuf.buffer;
		auto bTl	     = bMem;
		bTl.buffer	     = treeLeafBuf.buffer;
		auto bCn2	     = bMem;
		bCn2.buffer	     = gpuCntBuf.buffer;
		gnCfg.bufferBarriers = { bTc, bTl, bCn2 };
		pipelines.add( gnCfg );

		rasterConfig_t pCfg{};
		pCfg.name	     = "STrees_Particles";
		pCfg.shaderPathVert  = PROJECT_ROOT_DIR "/projects/STrees/shaders/particles.vert";
		pCfg.shaderPathFrag  = PROJECT_ROOT_DIR "/projects/STrees/shaders/particles.frag";
		pCfg.drawImage	     = &drawImage;
		pCfg.depthImage	     = &depthImage;
		pCfg.clearColor	     = true;
		pCfg.clearColorValue = { 0.04f, 0.04f, 0.06f, 1.0f };
		pCfg.clearDepth	     = true;
		pCfg.depthTest	     = true;
		pCfg.depthWrite	     = true;
		pCfg.descriptors     = {
			{ 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( camBuf.buffer ); } },
			{ 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( partBuf.buffer ); } } };
		pCfg.dispatch = [ this ]( VkCommandBuffer cmd ) { vkCmdDraw( cmd, particleCount * 6u, 1, 0, 0 ); };
		pipelines.add( pCfg );

		rasterConfig_t capCfg{};
		capCfg.name	      = "STrees_Capsules";
		capCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/STrees/shaders/tree_capsule.vert";
		capCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/STrees/shaders/tree_capsule.frag";
		capCfg.drawImage      = &drawImage;
		capCfg.depthImage     = &depthImage;
		capCfg.depthTest      = true;
		capCfg.depthWrite     = true;
		capCfg.descriptors    = {
		       { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( camBuf.buffer ); } },
		       { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( treeCapBuf.buffer ); } } };
		capCfg.dispatch = [ this ]( VkCommandBuffer cmd ) { vkCmdDrawIndirect( cmd, gpuCntBuf.buffer, 16, 1, 16 ); };
		pipelines.add( capCfg );

		rasterConfig_t leafCfg{};
		leafCfg.name	       = "STrees_Leaves";
		leafCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/STrees/shaders/tree_leaf.vert";
		leafCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/STrees/shaders/tree_leaf.frag";
		leafCfg.drawImage      = &drawImage;
		leafCfg.depthImage     = &depthImage;
		leafCfg.depthTest      = true;
		leafCfg.depthWrite     = true;
		leafCfg.descriptors    = {
		       { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( camBuf.buffer ); } },
		       { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( treeLeafBuf.buffer ); } } };
		leafCfg.dispatch = [ this ]( VkCommandBuffer cmd ) { vkCmdDrawIndirect( cmd, gpuCntBuf.buffer, 32, 1, 16 ); };
		pipelines.add( leafCfg );

		rasterConfig_t boxCfg{};
		boxCfg.name	      = "STrees_Box";
		boxCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/STrees/shaders/box.vert";
		boxCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/STrees/shaders/box.frag";
		boxCfg.drawImage      = &drawImage;
		boxCfg.depthImage     = &depthImage;
		boxCfg.topology	      = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
		boxCfg.blendMode      = blendMode_t::ALPHA;
		boxCfg.depthTest      = true;
		boxCfg.depthWrite     = false;
		boxCfg.descriptors    = {
		       { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( camBuf.buffer ); } } };
		boxCfg.dispatch = []( VkCommandBuffer cmd ) { vkCmdDraw( cmd, 24, 1, 0, 0 ); };
		pipelines.add( boxCfg );

		rasterConfig_t ovCfg{};
		ovCfg.name	     = "STrees_Overlay";
		ovCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/STrees/shaders/tree_overlay.vert";
		ovCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/STrees/shaders/tree_overlay.frag";
		ovCfg.drawImage	     = &drawImage;
		ovCfg.depthImage     = &depthImage;
		ovCfg.topology	     = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
		ovCfg.blendMode	     = blendMode_t::ALPHA;
		ovCfg.depthTest	     = false;
		ovCfg.depthWrite     = false;
		ovCfg.descriptors    = {
		       { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( overlayBuf.buffer ); } },
		       { 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( camBuf.buffer ); } } };
		ovCfg.dispatch = [ this ]( VkCommandBuffer cmd ) {
			if ( showOverlay && ovVertCount >= 2 ) vkCmdDraw( cmd, ovVertCount, 1, 0, 0 );
		};
		pipelines.add( ovCfg );
		VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
		sci.magFilter	 = VK_FILTER_NEAREST;
		sci.minFilter	 = VK_FILTER_NEAREST;
		sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		vkCreateSampler( vkCtx.device, &sci, nullptr, &aoSampler );
		computeConfig_t aoCfg{};
		aoCfg.name	  = "STrees_AOShadow";
		aoCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/STrees/shaders/ao_shadow.comp";
		aoCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &drawImage ); } },
		    { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, aoSampler, [ this ]() { return resource_t( &depthImage ); },
		      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gridCntBuf.buffer ); } },
		    { 3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( camBuf.buffer ); } },
		    { 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( canopyGridBuf.buffer ); } } };
		pipelines.add( aoCfg );

		if ( text.registerFont( "hudFont", PROJECT_ROOT_DIR "/assets/codepage437.png" ) ) {
			text.addLayer( "hudBg", "hudFont" );
			text.addLayer( "hudHi", "hudFont" );
		}
	}

	void onUpdate( float dt ) override {
		if ( terminal.active || walrus.active ) return;
		if ( input.getState4( KEY_G ) == KEYSTATE_RISING ) showGround = !showGround;
		if ( input.getState4( KEY_R ) == KEYSTATE_RISING ) {
			vkDeviceWaitIdle( vkCtx.device );
			uint32_t sd = genSeed();
			spawnScene( sd );
			treeSim.clearAll( sd );
			lastGrassSeeded = 0;
			if ( gpuCntBuf.info.pMappedData ) std::memset( gpuCntBuf.info.pMappedData, 0, 64 );
			for ( uint32_t i = 0; i < particleCount; ++i ) {
				bool isRock = false;
				for ( const auto& w : dropWaves )
					if ( i >= w.startIdx && i < w.startIdx + w.count ) {
						isRock = true;
						break;
					}
				glm::vec3 p = glm::vec3( cpuPts[ i ].posInvMass );
				if ( isRock ) p.y = -0.175f + ( p.y - 0.06f ) * 0.35f;
				treeSim.registerSettledSoil( p, cpuPts[ i ].prevRadius.w, isRock );
			}
		}
		if ( input.getState4( KEY_H ) == KEYSTATE_RISING ) showOverlay = !showOverlay;
		if ( input.getState4( KEY_P ) == KEYSTATE_RISING ) {
			treeSim.raining = !treeSim.raining;
			if ( !treeSim.raining ) treeSim.rainDrops.clear();
		}
		if ( input.getState4( KEY_1 ) == KEYSTATE_RISING ) toolMode = 0;
		if ( input.getState4( KEY_2 ) == KEYSTATE_RISING ) toolMode = 1;
		if ( input.getState4( KEY_3 ) == KEYSTATE_RISING ) toolMode = 2;
		if ( input.getState4( KEY_4 ) == KEYSTATE_RISING ) toolMode = 3;
		if ( input.getState4( MOUSE_BUTTON_RIGHT ) == KEYSTATE_ON ) {
			vec2 d = input.getMouseDelta();
			camYaw -= d.x * 0.007f;
			camPitch = std::clamp( camPitch + d.y * 0.007f, -1.42f, 1.42f );
		}
		vec2 w = input.getMouseWheel();
		if ( w.y != 0.0f ) camDist = std::clamp( camDist * ( w.y > 0.0f ? 0.90f : 1.11f ), 0.55f, 4.5f );

		float ar = ( drawExtent.height > 0 ) ? float( drawExtent.width ) / float( drawExtent.height ) : 16.0f / 9.0f;
		glm::vec3 eye( std::sin( camYaw ) * std::cos( camPitch ) * camDist, std::sin( camPitch ) * camDist,
			       std::cos( camYaw ) * std::cos( camPitch ) * camDist );
		glm::mat4 view = glm::lookAt( eye, glm::vec3( 0.0f ), glm::vec3( 0, 1, 0 ) );
		glm::mat4 proj = glm::perspective( glm::radians( 45.0f ), ar, 0.05f, 12.0f );
		proj[ 1 ][ 1 ] *= -1.0f;
		glm::mat4 vp = proj * view;

		if ( nextWaveIdx < dropWaves.size() ) {
			if ( --waveCooldown <= 0 ) {
				// Release ~20 chunks (one full wave) every 12 frames
				for ( int k = 0; k < 20 && nextWaveIdx < dropWaves.size(); ++k )
					activateNextWave();
				waveCooldown = 5;
			}
		}
		gpuImpulse_t pops[ 64 ]{};
		int lmbState	    = input.getState4( MOUSE_BUTTON_LEFT );
		bool hasRay	    = false;
		glm::vec3 rayOrigin = eye, rayDir( 0.0f, -1.0f, 0.0f );
		bool strongClick    = ( lmbState == KEYSTATE_RISING );
		bool clickedToolbar = false;

		if ( lmbState == KEYSTATE_RISING ) {
			auto* hi = text.getLayer( "hudHi" );
			ivec2 mp = input.getMousePos();
			int winW = 1, winH = 1;
			SDL_GetWindowSize( window.handle, &winW, &winH );
			uint32_t glyphW = ( hi->cols > 0 ) ? std::max( 1u, uint32_t( winW ) / hi->cols ) : 16u;
			uint32_t glyphH = ( hi->rows > 0 ) ? std::max( 1u, uint32_t( winH ) / hi->rows ) : 16u;
			uint32_t cellX	= uint32_t( mp.x ) / glyphW;
			uint32_t cellY	= uint32_t( mp.y ) / glyphH;
			if ( cellY <= 2u ) {
				for ( const auto& btn : uiButtons ) {
					if ( cellX >= btn.x0 && cellX <= btn.x1 ) {
						clickedToolbar = true;
						if ( btn.id >= 0 && btn.id <= 3 )
							toolMode = btn.id;
						else if ( btn.id == 4 )
							showOverlay = !showOverlay;
						else if ( btn.id == 6 ) {
							treeSim.raining = !treeSim.raining;
							if ( !treeSim.raining ) treeSim.rainDrops.clear();
						} else if ( btn.id == 5 ) {
							vkDeviceWaitIdle( vkCtx.device );
							uint32_t sd = genSeed();
							spawnScene( sd );
							treeSim.clearAll( sd );
							lastGrassSeeded = 0;
							if ( gpuCntBuf.info.pMappedData ) std::memset( gpuCntBuf.info.pMappedData, 0, 64 );
							for ( uint32_t i = 0; i < particleCount; ++i ) {
								bool isRock = false;
								for ( const auto& w : dropWaves )
									if ( i >= w.startIdx && i < w.startIdx + w.count ) {
										isRock = true;
										break;
									}
								glm::vec3 p = glm::vec3( cpuPts[ i ].posInvMass );
								if ( isRock ) p.y = -0.175f + ( p.y - 0.06f ) * 0.35f;
								treeSim.registerSettledSoil( p, cpuPts[ i ].prevRadius.w, isRock );
							}
						}
						break;
					}
				}
			}
		}

		vec2 nmp      = input.getNormalizedMousePos();
		float ndcX    = nmp.x * 2.0f - 1.0f;
		float ndcY    = nmp.y * 2.0f - 1.0f;
		glm::mat4 inv = glm::inverse( vp );
		glm::vec4 p0  = inv * glm::vec4( ndcX, ndcY, 0.0f, 1.0f );
		glm::vec4 p1  = inv * glm::vec4( ndcX, ndcY, 1.0f, 1.0f );
		glm::vec3 ro  = glm::vec3( p0 ) / p0.w;
		glm::vec3 rd  = glm::normalize( glm::vec3( p1 ) / p1.w - ro );

		hoverHitValid = treeSim.hitSoilParticleRay( ro, rd, hoverHitPos, hoverHitRock );

		if ( !clickedToolbar && ( lmbState == KEYSTATE_RISING || lmbState == KEYSTATE_ON ) ) {
			bool forceActive = ( toolMode == 3 ) || input.shiftHeld();
			if ( !forceActive ) {
				if ( lmbState == KEYSTATE_RISING ) {
					if ( hoverHitValid ) {
						treeSim.shootSeedDirect( hoverHitPos - rd * 0.22f, rd, genSeed(), toolMode );
					} else if ( std::abs( rd.y ) > 1e-4f ) {
						float planeY	  = -0.035f;
						float tHit	  = ( planeY - ro.y ) / rd.y;
						glm::vec3 planePt = ro + rd * tHit;
						if ( tHit > 0.0f && std::abs( planePt.x ) <= 0.82f && std::abs( planePt.z ) <= 0.82f ) {
							treeSim.shootSeedDirect( planePt - rd * 0.22f, rd, genSeed(), toolMode );
						}
					}
				}
			} else {
				glm::vec3 bMin( -0.85f, -0.38f, -0.85f ), bMax( 0.85f, 0.38f, 0.85f );
				float t0 = 0.0f, t1 = 1e9f;
				for ( int ax = 0; ax < 3; ++ax ) {
					if ( std::abs( rd[ ax ] ) < 1e-6f ) {
						if ( ro[ ax ] < bMin[ ax ] || ro[ ax ] > bMax[ ax ] ) {
							t0 = 1.0f;
							t1 = 0.0f;
						}
					} else {
						float invD = 1.0f / rd[ ax ];
						float ta   = ( bMin[ ax ] - ro[ ax ] ) * invD;
						float tb   = ( bMax[ ax ] - ro[ ax ] ) * invD;
						if ( ta > tb ) std::swap( ta, tb );
						t0 = std::max( t0, ta );
						t1 = std::min( t1, tb );
					}
				}
				if ( t1 >= t0 ) {
					hasRay		 = true;
					rayOrigin	 = ro;
					rayDir		 = rd;
					glm::vec3 entry	 = ro + rd * t0;
					glm::vec3 exitPt = ro + rd * t1;
					pops[ 63 ].segA	 = glm::vec4( entry, 0.16f );
					pops[ 63 ].segB	 = glm::vec4( exitPt, ( lmbState == KEYSTATE_RISING ) ? 680.0f : 300.0f );
				}
			}
		}
		if ( ( ++soilSyncCounter % 15u ) == 0u && plantParticleStart > 0 && soilReadbackBuf.info.pMappedData ) {
			const auto* rb = static_cast< const gpuParticle_t* >( soilReadbackBuf.info.pMappedData );
			treeSim.rebuildSoilCells();
			for ( uint32_t i = 0; i < plantParticleStart; ++i ) {
				glm::vec3 q = glm::vec3( rb[ i ].posInvMass );
				if ( q.y <= 0.08f && std::abs( q.x ) <= 0.86f && std::abs( q.z ) <= 0.86f )
					treeSim.registerSettledSoil( q, rb[ i ].prevRadius.w, rb[ i ].velMat.w != 0.0f );
			}
		}
		treeSim.stepPhysics( 0.016f, hasRay, rayOrigin, rayDir, strongClick );
		uint32_t livePlantParts = ( particleCount > plantParticleStart ) ? std::min( 16384u, particleCount - plantParticleStart ) : 0u;
		if ( livePlantParts > 0 && plantReadbackBuf.info.pMappedData ) {
			const auto* rbPts = static_cast< const gpuParticle_t* >( plantReadbackBuf.info.pMappedData );
			for ( uint32_t k = 0; k < livePlantParts; ++k ) {
				uint32_t pIdx = plantParticleStart + k;
				int nIdx      = ( pIdx < xpbdPartToNode.size() ) ? xpbdPartToNode[ pIdx ] : -1;
				if ( nIdx >= 0 && nIdx < int( treeSim.nodePool.size() ) && treeSim.nodePool[ nIdx ].active &&
				     treeSim.nodePool[ nIdx ].broken ) {
					glm::vec3 simPos = glm::vec3( rbPts[ k ].posInvMass );
					if ( glm::length( simPos ) < 2.5f ) {
						auto& nd = treeSim.nodePool[ nIdx ];
						if ( nd.isRoot || nd.parent < 0 )
							nd.pos = glm::mix( nd.pos, simPos, 0.08f );
						else {
							glm::vec3 pPos = treeSim.nodePool[ nd.parent ].pos;
							glm::vec3 diff = simPos - pPos;
							float d	       = glm::length( diff );
							float maxDist  = nd.restLen * 1.45f;
							if ( d > maxDist && d > 1e-5f ) simPos = pPos + ( diff / d ) * maxDist;
							nd.pos = glm::mix( nd.pos, simPos, 0.45f );
						}
					}
				}
			}
		}

		pendingDecayCopyCount = 0;
		pendingLinkCopyCount  = 0;
		auto* dstPts	      = static_cast< gpuParticle_t* >( decayStgBuf.info.pMappedData );
		auto* dstLinks	      = static_cast< gpuConstraint_t* >( plantLinkStgBuf.info.pMappedData );
		uint32_t addedPts = 0, addedLinks = 0;
		uint32_t basePtOffset = particleCount, baseLinkOffset = linkCount;

		for ( const auto& pp : treeSim.pendingPlantParticles ) {
			if ( !pp.isRoot ) continue;
			if ( particleCount + addedPts >= maxParticles || addedPts >= 4096u ) break;
			uint32_t newPartIdx = particleCount + addedPts;
			if ( pp.nodeIdx >= 0 && pp.nodeIdx < int( treeSim.nodePool.size() ) )
				treeSim.nodePool[ pp.nodeIdx ].xpbdParticle = int( newPartIdx );
			if ( newPartIdx < xpbdPartToNode.size() ) xpbdPartToNode[ newPartIdx ] = pp.nodeIdx;
			glm::vec3 col	     = pp.isRoot ? glm::vec3( 0.56f, 0.38f, 0.20f ) : glm::vec3( 0.36f, 0.24f, 0.13f );
			dstPts[ addedPts++ ] = { glm::vec4( pp.pos, pp.invMass ), glm::vec4( pp.pos, std::max( 0.002f, pp.radius ) ),
						 glm::vec4( 0.0f, 0.0f, 0.0f, -2.0f ), glm::vec4( col, 1.0f ) };
			if ( pp.parentParticle >= 0 && linkCount + addedLinks < maxLinks && addedLinks < 8192u ) {
				dstLinks[ addedLinks++ ] = { uint32_t( pp.parentParticle ), newPartIdx, std::max( 0.004f, pp.restLen ),
							     pp.breakStrain };
			}
			if ( ( pp.isRoot || pp.parentParticle < 0 ) && linkCount + addedLinks + 3 < maxLinks && addedLinks + 3 < 8192u ) {
				int anchors = 0;
				for ( uint32_t s = 0; s < plantParticleStart && anchors < 3; s += 37u ) {
					glm::vec3 sp = glm::vec3( cpuPts[ s ].posInvMass );
					float d	     = glm::distance( sp, pp.pos );
					if ( d > 0.006f && d < 0.026f ) {
						dstLinks[ addedLinks++ ] = { s, newPartIdx, d, 0.42f };
						anchors++;
					}
				}
			}
		}
		treeSim.pendingPlantParticles.clear();

		for ( const auto& sp : treeSim.pendingSoilParticles ) {
			if ( particleCount + addedPts >= maxParticles || addedPts >= 4096u ) break;
			dstPts[ addedPts++ ] = { glm::vec4( sp.pos, 1.0f ), glm::vec4( sp.pos, sp.radius ), glm::vec4( sp.vel, 0.0f ),
						 glm::vec4( sp.color, 1.0f ) };
		}
		treeSim.pendingSoilParticles.clear();

		if ( addedPts > 0 ) {
			pendingDecayDstOffset = basePtOffset;
			pendingDecayCopyCount = addedPts;
			particleCount += addedPts;
		}
		if ( addedLinks > 0 ) {
			pendingLinkDstOffset = baseLinkOffset;
			pendingLinkCopyCount = addedLinks;
			linkCount += addedLinks;
		}
		int pushN = std::min( 63, int( treeSim.activeSoilPushes.size() ) );
		for ( int i = 0; i < pushN; ++i ) {
			const auto& sp = treeSim.activeSoilPushes[ i ];
			pops[ i ].segA = glm::vec4( sp.a, sp.radius );
			pops[ i ].segB = glm::vec4( sp.b, sp.strength );
		}
		treeSim.activeSoilPushes.clear();
		if ( hoverHitValid ) {
			glm::vec3 sphCol = ( toolMode == 3 ) ? glm::vec3( 1.00f, 0.42f, 0.35f )
							     : ( hoverHitRock ? glm::vec3( 0.85f, 0.45f, 0.45f ) : glm::vec3( 0.96f, 0.94f, 0.88f ) );
			treeSim.gpuCapsules.push_back( { glm::vec4( hoverHitPos, 0.0055f ), glm::vec4( hoverHitPos, 0.0055f ),
							 glm::vec4( sphCol, 2.0f ), glm::vec4( sphCol, 1.0f ) } );
			const float axLen	  = 0.026f;
			const float baseR	  = 0.0024f;
			const float tipR	  = 0.0004f;
			const glm::vec3 axes[ 3 ] = { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } };
			const glm::vec3 cols[ 3 ] = { { 0.96f, 0.24f, 0.28f }, { 0.26f, 0.92f, 0.42f }, { 0.28f, 0.56f, 1.00f } };
			for ( int a = 0; a < 3; ++a ) {
				glm::vec3 p0 = hoverHitPos + axes[ a ] * 0.0075f;
				glm::vec3 p1 = hoverHitPos + axes[ a ] * axLen;
				treeSim.gpuCapsules.push_back( { glm::vec4( p0, baseR ), glm::vec4( p1, tipR ), glm::vec4( cols[ a ], 2.0f ),
								 glm::vec4( cols[ a ] * 1.15f, 1.0f ) } );
			}
		}
		treeCapCount	  = std::min( 524288u, uint32_t( treeSim.gpuCapsules.size() ) );
		treeLeafVertCount = std::min( 1048576u, uint32_t( treeSim.gpuLeafVerts.size() ) );

		ovVertCount = std::min( 1048576u, uint32_t( treeSim.gpuOverlayLines.size() ) );
		if ( ovVertCount > 0 )
			std::memcpy( overlayBuf.info.pMappedData, treeSim.gpuOverlayLines.data(), ovVertCount * sizeof( treeOverlayLineGPU_t ) );
		std::memcpy( impBuf.info.pMappedData, pops, sizeof( pops ) );

		glm::vec3 fwd	= glm::normalize( -eye );
		glm::vec3 right = glm::normalize( glm::cross( fwd, glm::vec3( 0, 1, 0 ) ) );
		glm::vec3 up	= glm::cross( right, fwd );
		cameraUBO_t ubo{ vp, glm::vec4( right, treeSim.sunDir.x ), glm::vec4( up, treeSim.sunDir.y ), glm::vec4( eye, treeSim.sunDir.z ) };
		std::memcpy( camBuf.info.pMappedData, &ubo, sizeof( ubo ) );
		if ( soilHBuf.info.pMappedData ) std::memcpy( soilHBuf.info.pMappedData, treeSim.soilHeight, 1024 * 4 );
		if ( grassBuf.info.pMappedData && gpuCntBuf.info.pMappedData && treeSim.grassBlades.size() > lastGrassSeeded ) {
			struct gb_t {
				glm::vec4 a, b;
			};
			auto* gb      = static_cast< gb_t* >( grassBuf.info.pMappedData );
			uint32_t* cnt = static_cast< uint32_t* >( gpuCntBuf.info.pMappedData );
			for ( size_t i = lastGrassSeeded; i < treeSim.grassBlades.size() && cnt[ 0 ] < 65536u; ++i ) {
				const auto& g	 = treeSim.grassBlades[ i ];
				gb[ cnt[ 0 ]++ ] = { glm::vec4( g.pos, g.h ), glm::vec4( g.phase, g.shade, 1.0f, float( g.gen ) ) };
			}
			lastGrassSeeded = uint32_t( treeSim.grassBlades.size() );
		}
		if ( auto* tp = pipelines.get( "STrees_TreeSim" ); tp && !treeSim.nodePool.empty() && treeNodeBuf.info.pMappedData ) {
			struct gpuNd {
				glm::vec4 a, b, c, d, e, f;
			};
			auto* gn	 = static_cast< gpuNd* >( treeNodeBuf.info.pMappedData );
			gpuTreeNodeCount = std::min( 131072u, uint32_t( treeSim.nodePool.size() ) );
			for ( uint32_t i = 0; i < gpuTreeNodeCount; ++i ) {
				const auto& n = treeSim.nodePool[ i ];
				uint32_t fl   = ( n.active ? 1u : 0u ) | ( n.broken ? 2u : 0u ) | ( n.isRoot ? 4u : 0u ) | ( n.isTip ? 8u : 0u ) |
					      ( uint32_t( n.parent + 1 ) << 8u );
				float fb = 0;
				std::memcpy( &fb, &fl, 4 );
				float ls       = ( !n.isRoot && !n.broken && n.depth >= 2 && treeSim.plants[ n.plantId ].genes.species < 2 )
						     ? ( treeSim.plants[ n.plantId ].genes.species == 1 ? 0.0055f : 0.0075f ) *
							   treeSim.plants[ n.plantId ].genes.leafScale
						     : 0.0f;
				glm::vec3 pCol = ( n.parent >= 0 ) ? treeSim.nodePool[ n.parent ].color : n.color;
				gn[ i ]	       = { glm::vec4( n.pos, n.restLen ),
						   glm::vec4( n.prevPos, fb ),
						   glm::vec4( n.restPos, n.bendStiff * ( n.isRoot ? 0.65f : 0.42f ) ),
						   glm::vec4( n.dir, n.twistAngle ),
						   glm::vec4( n.color, n.radius ),
						   glm::vec4( pCol, ls ) };
			}
		}
	}

	void onRecord( VkCommandBuffer cmd ) override {
		if ( pendingDecayCopyCount > 0 ) {
			VkBufferCopy cp{ 0, size_t( pendingDecayDstOffset ) * sizeof( gpuParticle_t ),
					 size_t( pendingDecayCopyCount ) * sizeof( gpuParticle_t ) };
			vkCmdCopyBuffer( cmd, decayStgBuf.buffer, partBuf.buffer, 1, &cp );
			pendingDecayCopyCount = 0;
		}
		if ( pendingLinkCopyCount > 0 ) {
			VkBufferCopy cpl{ 0, size_t( pendingLinkDstOffset ) * sizeof( gpuConstraint_t ),
					  size_t( pendingLinkCopyCount ) * sizeof( gpuConstraint_t ) };
			vkCmdCopyBuffer( cmd, plantLinkStgBuf.buffer, linkBuf.buffer, 1, &cpl );
			pendingLinkCopyCount = 0;
		}
		VkBufferMemoryBarrier2 bCopy{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
		bCopy.srcStageMask		    = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
		bCopy.srcAccessMask		    = VK_ACCESS_2_TRANSFER_WRITE_BIT;
		bCopy.dstStageMask		    = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		bCopy.dstAccessMask		    = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
		bCopy.buffer			    = partBuf.buffer;
		bCopy.size			    = VK_WHOLE_SIZE;
		VkBufferMemoryBarrier2 bLinkCopy    = bCopy;
		bLinkCopy.buffer		    = linkBuf.buffer;
		VkBufferMemoryBarrier2 bCopies[ 2 ] = { bCopy, bLinkCopy };
		VkDependencyInfo depCopy{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
		depCopy.bufferMemoryBarrierCount = 2;
		depCopy.pBufferMemoryBarriers	 = bCopies;
		vkCmdPipelineBarrier2( cmd, &depCopy );
		auto* g	    = pipelines.get( "STrees_Grid" );
		auto* s	    = pipelines.get( "STrees_XPBD" );
		uint32_t sd = genSeed(), fr = uint32_t( vkCtx.frameNumber );
		if ( g && s ) {
			auto runPhase = [ & ]( uint32_t cnt, uint32_t ph ) {
				s->pushConstants.param0 = cnt;
				s->pushConstants.param1 = ph;
				s->computeCfg.dispatch	= [ n = ( cnt + 255u ) / 256u ]( VkCommandBuffer c ) { vkCmdDispatch( c, n, 1, 1 ); };
				s->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
			};
			for ( int sub = 0; sub < 2; ++sub ) {
				runPhase( particleCount, 0u );
				for ( int colIt = 0; colIt < 4; ++colIt ) {
					g->pushConstants.param0 = particleCount;
					g->pushConstants.param1 = 0u;
					g->computeCfg.dispatch	= []( VkCommandBuffer c ) { vkCmdDispatch( c, ( GRID_CELLS + 255u ) / 256u, 1, 1 ); };
					g->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );

					g->pushConstants.param0 = particleCount;
					g->pushConstants.param1 = 1u;
					g->computeCfg.dispatch	= [ n = ( particleCount + 255u ) / 256u ]( VkCommandBuffer c ) {
						 vkCmdDispatch( c, n, 1, 1 );
					};
					g->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );

					runPhase( particleCount, 2u );
				}
				for ( int it = 0; it < 4; ++it ) {
					runPhase( linkCount, 1u );
					runPhase( particleCount, 3u );
				}
				for ( int rIt = 0; rIt < 2; ++rIt ) {
					runPhase( fragCount, 5u );
					runPhase( particleCount, 6u );
					runPhase( particleCount, 7u );
				}
				runPhase( particleCount, 4u );
			}
			if ( ( soilSyncCounter % 15u ) == 14u && plantParticleStart > 0 ) {
				VkBufferCopy sc{ 0, 0, size_t( plantParticleStart ) * sizeof( gpuParticle_t ) };
				vkCmdCopyBuffer( cmd, partBuf.buffer, soilReadbackBuf.buffer, 1, &sc );
			}
			if ( particleCount > plantParticleStart ) {
				uint32_t cnt = std::min( 16384u, particleCount - plantParticleStart );
				VkBufferMemoryBarrier2 preRb{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
				preRb.srcStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
				preRb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
				preRb.dstStageMask  = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
				preRb.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
				preRb.buffer	    = partBuf.buffer;
				preRb.size	    = VK_WHOLE_SIZE;
				VkDependencyInfo depRb{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
				depRb.bufferMemoryBarrierCount = 1;
				depRb.pBufferMemoryBarriers    = &preRb;
				vkCmdPipelineBarrier2( cmd, &depRb );
				VkBufferCopy rbCp{ size_t( plantParticleStart ) * sizeof( gpuParticle_t ), 0,
						   size_t( cnt ) * sizeof( gpuParticle_t ) };
				vkCmdCopyBuffer( cmd, partBuf.buffer, plantReadbackBuf.buffer, 1, &rbCp );
			}
		}
		VkClearColorValue bgClr	     = { { 0.04f, 0.04f, 0.06f, 1.0f } };
		VkImageSubresourceRange cRng = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_GENERAL, &bgClr, 1, &cRng );
		if ( !showGround ) {
			vk::syncImage( cmd, depthImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true );
			VkClearDepthStencilValue dClr{ 0.0f, 0 };
			VkImageSubresourceRange dRng = vk::subresourceRange( VK_IMAGE_ASPECT_DEPTH_BIT );
			vkCmdClearDepthStencilImage( cmd, depthImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dClr, 1, &dRng );
		}
		if ( auto* tp = pipelines.get( "STrees_TreeSim" ); tp && gpuTreeNodeCount > 0 ) {
			for ( uint32_t ph = 0; ph < 5; ++ph ) {
				tp->pushConstants.param0 = gpuTreeNodeCount;
				tp->pushConstants.param1 = ph == 0 ? 0u : 1u;
				tp->computeCfg.dispatch	 = [ n = ( gpuTreeNodeCount + 255u ) / 256u ]( VkCommandBuffer c ) {
					 vkCmdDispatch( c, n, 1, 1 );
				};
				tp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
			}
		}
		if ( treeCapCount > 0 )
			vkCmdUpdateBuffer( cmd, treeCapBuf.buffer, 0, treeCapCount * sizeof( treeCapsuleGPU_t ), treeSim.gpuCapsules.data() );
		if ( auto* gp = pipelines.get( "STrees_GrassSim" ); gp && gpuCntBuf.info.pMappedData ) {
			uint32_t* cnt = static_cast< uint32_t* >( gpuCntBuf.info.pMappedData );
			cnt[ 1 ]      = treeCapCount;
			cnt[ 2 ]      = 0u;
			cnt[ 4 ]      = 36u;
			cnt[ 5 ]      = treeCapCount;
			cnt[ 6 ]      = 0u;
			cnt[ 7 ]      = 0u;
			cnt[ 8 ]      = 0u;
			cnt[ 9 ]      = 1u;
			cnt[ 10 ]     = 0u;
			cnt[ 11 ]     = 0u;
			uint32_t gN   = std::min( 65536u, cnt[ 0 ] );
			if ( gN > 0 ) {
				uint32_t dtB = 0;
				float dtf    = 0.016f;
				std::memcpy( &dtB, &dtf, 4 );
				gp->pushConstants.param0 = 65536u;
				gp->pushConstants.param1 = dtB;
				gp->computeCfg.dispatch	 = [ n = ( gN + 255u ) / 256u ]( VkCommandBuffer c ) { vkCmdDispatch( c, n, 1, 1 ); };
				gp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
			}
			if ( auto* gnp = pipelines.get( "STrees_TreeGen" ); gnp ) {
				vkCmdFillBuffer( cmd, canopyGridBuf.buffer, 0, 64 * 48 * 64 * 4, 0 );
				VkBufferMemoryBarrier2 bCan{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
				bCan.srcStageMask  = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
				bCan.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
				bCan.dstStageMask  = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
				bCan.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
				bCan.buffer	   = canopyGridBuf.buffer;
				bCan.size	   = VK_WHOLE_SIZE;
				VkDependencyInfo depCan{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
				depCan.bufferMemoryBarrierCount = 1;
				depCan.pBufferMemoryBarriers	= &bCan;
				vkCmdPipelineBarrier2( cmd, &depCan );
				uint32_t maxDis = std::max( gpuTreeNodeCount, std::min( 65536u, cnt[ 0 ] ) );
				if ( maxDis > 0 ) {
					gnp->pushConstants.param0 = gpuTreeNodeCount;
					gnp->pushConstants.param1 = 65536u;
					gnp->computeCfg.dispatch  = [ n = ( maxDis + 255u ) / 256u ]( VkCommandBuffer c ) {
						 vkCmdDispatch( c, n, 1, 1 );
					};
					gnp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
				}
			}
			treeCapCount	  = std::min( 524288u, std::max( treeCapCount, cnt[ 1 ] ) );
			treeLeafVertCount = std::min( 1048576u, std::max( treeLeafVertCount, cnt[ 2 ] ) );
		}
		if ( showGround ) {
			if ( auto* p = pipelines.get( "STrees_Particles" ) ) p->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
		}
		if ( auto* tc = pipelines.get( "STrees_Capsules" ) ) tc->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
		if ( auto* tl = pipelines.get( "STrees_Leaves" ) ) tl->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
		if ( auto* ao = pipelines.get( "STrees_AOShadow" ) ) {
			ao->computeCfg.dispatch = [ ext = drawExtent ]( VkCommandBuffer c ) {
				vkCmdDispatch( c, ( ext.width + 15u ) / 16u, ( ext.height + 15u ) / 16u, 1 );
			};
			ao->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
		}
		if ( auto* b = pipelines.get( "STrees_Box" ) ) b->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
		if ( showOverlay && ovVertCount >= 2 ) {
			if ( auto* ov = pipelines.get( "STrees_Overlay" ) ) ov->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, sd, fr );
		}
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		if ( auto* hi = text.getLayer( "hudHi" ) ) {
			auto* bg	= text.getLayer( "hudBg" );
			textLayer_t* fg = hi;
			hi->clear();
			if ( bg ) bg->clear();
			uiButtons.clear();
			if ( bg )
				bg->drawRectConstant( { 0, 0 }, { bg->cols > 0 ? bg->cols - 1 : 0, 2 }, cChar_t( { 14, 11, 24 }, cp437::FILL_100 ) );
			if ( fg )
				for ( uint32_t x = 0; x < fg->cols; ++x )
					fg->writeChar( { x, 2 }, cp437::HORIZONTAL_SINGLE, { 115, 85, 195 } );

			uint32_t cx = 2;
			auto addBtn = [ & ]( const std::string& label, int id, bool activeBtn, glm::ivec3 activeCol ) {
				uint32_t x0 = cx;
				uint32_t x1 = cx + uint32_t( label.size() ) - 1;
				if ( x1 + 2 >= hi->cols ) return;
				if ( bg && activeBtn ) {
					bg->drawRectConstant( { x0, 0 }, { x1, 1 }, cChar_t( { 44, 32, 74 }, cp437::FILL_100 ) );
				}
				hi->writeString( { x0, 1 }, label, activeBtn ? activeCol : glm::ivec3{ 170, 162, 195 } );
				uiButtons.push_back( { x0, x1, id } );
				cx = x1 + 3;
			};

			addBtn( "[ 1: TREE SEED ]", 0, toolMode == 0, { 130, 245, 165 } );
			addBtn( "[ 2: SPREAD GRASS ]", 1, toolMode == 1, { 165, 240, 115 } );
			addBtn( "[ 3: WHEAT GRASS ]", 2, toolMode == 2, { 248, 215, 110 } );
			addBtn( "[ 4: APPLY FORCE ]", 3, toolMode == 3, { 255, 130, 120 } );
			addBtn( showOverlay ? "[ H: XYLEM/PHLOEM: ON ]" : "[ H: XYLEM/PHLOEM: OFF ]", 3, showOverlay, { 95, 210, 255 } );
			addBtn( treeSim.raining ? "[ P: RAIN: ON ]" : "[ P: RAIN: OFF ]", 5, treeSim.raining, { 135, 195, 255 } );
			addBtn( "[ R: RESET ]", 6, false, { 220, 200, 255 } );

			char statStr[ 128 ];
			int hr = int( treeSim.timeOfDay * 24.0f ) % 24;
			int mn = int( treeSim.timeOfDay * 1440.0f ) % 60;
			snprintf( statStr, sizeof( statStr ), "%s %02d:%02d | Plants:%d", treeSim.seasonName(), hr, mn,
				  int( treeSim.plants.size() ) );
			if ( cx + uint32_t( strlen( statStr ) ) + 2 < hi->cols ) {
				hi->writeString( { hi->cols - uint32_t( strlen( statStr ) ) - 2, 1 }, statStr, { 215, 205, 235 } );
			}
		}
	}

	void onShutdown() override {
		vkDeviceWaitIdle( vkCtx.device );
		vkCtx.destroyBuffer( partBuf );
		vkCtx.destroyBuffer( gridCntBuf );
		vkCtx.destroyBuffer( gridCellBuf );
		vkCtx.destroyBuffer( linkBuf );
		vkCtx.destroyBuffer( impBuf );
		vkCtx.destroyBuffer( dPosBuf );
		vkCtx.destroyBuffer( camBuf );
		vkCtx.destroyBuffer( fragBuf );
		vkCtx.destroyBuffer( restBuf );
		vkCtx.destroyBuffer( treeCapBuf );
		vkCtx.destroyBuffer( treeLeafBuf );
		vkCtx.destroyBuffer( overlayBuf );
		vkCtx.destroyBuffer( decayStgBuf );
		vkCtx.destroyBuffer( plantLinkStgBuf );
		vkCtx.destroyBuffer( plantReadbackBuf );
		vkCtx.destroyBuffer( soilReadbackBuf );
		vkCtx.destroyBuffer( treeNodeBuf );
		vkCtx.destroyBuffer( grassBuf );
		vkCtx.destroyBuffer( grassGridBuf );
		vkCtx.destroyBuffer( canopyGridBuf );
		vkCtx.destroyBuffer( gpuCntBuf );
		vkCtx.destroyBuffer( soilHBuf );
		if ( aoSampler != VK_NULL_HANDLE ) vkDestroySampler( vkCtx.device, aoSampler, nullptr );
	}
};

} // namespace
VIOLET_REGISTER_PROJECT( "STrees", "XPBD Soft-Body Trees, Canopy & Grass Physics", "folderIcon.png", sTreesApp_t, "projects/STrees/main.cpp",
			 "projects/STrees/treeSystem.h", "projects/STrees/shaders/sim_tree.comp", "projects/STrees/shaders/sim_xpbd.comp",
			 "projects/STrees/shaders/tree_capsule.vert", "projects/STrees/shaders/tree_capsule.frag" );