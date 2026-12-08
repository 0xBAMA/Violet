#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <random>
#include <string>
#include <vector>

struct treeCapsuleGPU_t {
	glm::vec4 aRadius, bRadius, colorA, colorB;
};
struct treeLeafVertGPU_t {
	glm::vec4 posU, normalV, colorKind;
};
struct treeOverlayLineGPU_t {
	glm::vec4 pos;
	glm::vec4 color;
};

// 0 = Broadleaf Tree (multi-strand crown), 1 = Conifer Tree (multi-strand spire),
// 2 = Single-Bladed Grass, 3 = Multi-Bladed Wheat Grass (with golden seed head)
struct seedGenetics_t {
	int species = 0;
	float vigor = 1.0f, branchSpread = 0.5f, segScale = 1.0f;
	float rootBias = 1.0f, leafScale = 1.0f, hueShift = 0.0f;
};

struct xpbdPlantSpawn_t {
	int nodeIdx;
	int parentParticle;
	glm::vec3 pos;
	float radius, invMass, restLen, breakStrain;
	bool isRoot;
};
struct decomposedSoilSpawn_t {
	glm::vec3 pos, vel;
	float radius;
	glm::vec3 color;
};

// Cosserat Rod Element (Li et al. 2025: position + embedded director frame q + Darboux rest vector + strand count)
struct plantNode_t {
	bool active = false;
	int plantId = -1, parent = -1, depth = 0, divisions = 0, xpbdParticle = -1;
	int strandCount = 1;
	bool isRoot = false, isTip = true, isLeader = false, broken = false;
	float breakAge = 0.0f, twistAngle = 0.0f, radius = 0.003f, restLen = 0.018f;
	float bendStiff = 0.72f, maxStrain = 0.48f;
	float water = 0.85f, glucose = 0.85f, waterFlux = 0.0f, glucoseFlux = 0.0f;
	glm::quat q{ 1.0f, 0.0f, 0.0f, 0.0f };
	glm::vec3 omega{ 0.0f };
	glm::vec3 restDarboux{ 0.0f };
	glm::vec3 pos{ 0.0f }, prevPos{ 0.0f }, restPos{ 0.0f }, vel{ 0.0f };
	glm::vec3 dir{ 0.0f, 1.0f, 0.0f }, uAxis{ 1.0f, 0.0f, 0.0f }, vAxis{ 0.0f, 0.0f, 1.0f };
	glm::vec3 color{ 0.28f, 0.23f, 0.18f };
	std::vector< int > children;
};

struct plantRecord_t {
	bool active = true, dead = false;
	int rootCollarNode = -1;
	seedGenetics_t genes{};
	float waterPool = 0.90f, glucosePool = 0.90f, nutrientPool = 0.65f, health = 1.0f;
	float age = 0.0f, growTimer = 0.0f;
	int nodeCount = 0;
	glm::vec3 collarPos{ 0.0f, -0.04f, 0.0f };
};

struct treeSystem_t {
	static constexpr size_t MAX_POOLED_NODES = 1048576;

	struct seedProjectile_t {
		glm::vec3 pos{ 0.0f }, dir{ 0.0f, -1.0f, 0.0f };
		float speed = 5.4f;
		seedGenetics_t genes{};
		uint32_t seed = 1u;
		bool active   = true;
	};
	struct rainDrop_t {
		glm::vec3 pos{ 0.0f }, vel{ 0.0f, -1.75f, 0.0f };
		float moisture = 0.18f;
		bool active    = true;
	};
	// str > 0: outward soil displacement; str < 0: anti-erosion root binding pocket
	struct soilPush_t {
		glm::vec3 a, b;
		float radius, strength;
	};
	struct soilGrain_t {
		glm::vec3 pos;
		float radius;
		bool isRock;
	};

	std::vector< plantNode_t > nodePool;
	std::vector< int > freeNodes;
	std::vector< plantRecord_t > plants;
	std::vector< seedProjectile_t > seeds;
	std::vector< rainDrop_t > rainDrops;
	bool raining	= true;
	float rainTimer = 0.0f;
	std::vector< soilPush_t > activeSoilPushes;
	std::vector< decomposedSoilSpawn_t > pendingSoilParticles;
	std::vector< xpbdPlantSpawn_t > pendingPlantParticles;
	std::vector< soilGrain_t > rocks;
	std::vector< treeCapsuleGPU_t > gpuCapsules;
	std::vector< treeLeafVertGPU_t > gpuLeafVerts;
	std::vector< treeOverlayLineGPU_t > gpuOverlayLines;
	std::mt19937 rng{ 4242u };

	float timeOfDay = 0.34f, yearProgress = 0.12f;
	glm::vec3 sunDir{ 0.3f, 0.85f, 0.3f };
	float sunIntensity = 1.0f;

	static constexpr int HGRID = 32;
	static constexpr int W_NX = 24, W_NY = 12, W_NZ = 24;
	float soilHeight[ HGRID * HGRID ]{};
	float waterGrid[ W_NX * W_NY * W_NZ ]{};
	float nutrientGrid[ W_NX * W_NY * W_NZ ]{};

	// Spatial hash of actual soil particles so seeds spawn directly in particles and roots couple to them
	static constexpr int PGRID = 32;
	std::vector< soilGrain_t > soilCells[ PGRID * PGRID ];

	float sampleSurfaceY( float x, float z ) const {
		int px	    = std::clamp( int( ( x + 0.85f ) / 1.70f * PGRID ), 0, PGRID - 1 ),
		    pz	    = std::clamp( int( ( z + 0.85f ) / 1.70f * PGRID ), 0, PGRID - 1 );
		float bestY = -10.0f;
		for ( const auto& g : soilCells[ pz * PGRID + px ] )
			if ( !g.isRock && g.pos.y <= 0.16f && g.pos.y > bestY ) bestY = g.pos.y;
		return ( bestY > -9.0f ) ? bestY : sampleSoilHeight( x, z );
	}
	static constexpr int BGRID = 48;
	uint16_t branchGrid[ BGRID * BGRID * BGRID ]{};
	uint16_t branchOwner[ BGRID * BGRID * BGRID ]{};
	struct grassBlade_t {
		glm::vec3 pos;
		float h, phase, shade;
		int gen;
	};
	std::vector< grassBlade_t > grassBlades;
	static constexpr int GGRID = 128;
	uint8_t grassGrid[ GGRID * GGRID ]{};
	void rebuildBranchGrid() {
		std::memset( branchGrid, 0, sizeof( branchGrid ) );
		std::memset( branchOwner, 0, sizeof( branchOwner ) );
		for ( const auto& n : nodePool ) {
			if ( !n.active || n.broken || n.isRoot ) continue;
			int bx	    = std::clamp( int( ( n.pos.x + 0.85f ) / 1.70f * BGRID ), 0, BGRID - 1 ),
			    by	    = std::clamp( int( ( n.pos.y + 0.35f ) / 1.55f * BGRID ), 0, BGRID - 1 ),
			    bz	    = std::clamp( int( ( n.pos.z + 0.85f ) / 1.70f * BGRID ), 0, BGRID - 1 );
			uint16_t& c = branchGrid[ ( bz * BGRID + by ) * BGRID + bx ];
			int cell    = ( bz * BGRID + by ) * BGRID + bx;
			if ( c < 65535u ) c++;
			uint16_t pid	    = uint16_t( n.plantId + 1 );
			branchOwner[ cell ] = ( branchOwner[ cell ] == 0u || branchOwner[ cell ] == pid ) ? pid : 0xFFFFu;
		}
	}
	float sampleCanopyShade( glm::vec3 pos ) const {
		float shade    = 0.0f;
		glm::vec3 step = glm::normalize( glm::vec3( sunDir.x, std::max( 0.35f, sunDir.y ), sunDir.z ) ) * 0.065f;
		glm::vec3 q    = pos + glm::vec3( 0.0f, 0.04f, 0.0f );
		for ( int k = 1; k <= 12; ++k ) {
			q += step;
			if ( std::abs( q.x ) > 0.85f || std::abs( q.z ) > 0.85f || q.y > 1.20f ) break;
			int bx = std::clamp( int( ( q.x + 0.85f ) / 1.70f * BGRID ), 0, BGRID - 1 ),
			    by = std::clamp( int( ( q.y + 0.35f ) / 1.55f * BGRID ), 0, BGRID - 1 ),
			    bz = std::clamp( int( ( q.z + 0.85f ) / 1.70f * BGRID ), 0, BGRID - 1 );
			shade += float( branchGrid[ ( bz * BGRID + by ) * BGRID + bx ] ) * 0.14f;
		}
		return std::clamp( 1.0f - shade, 0.12f, 1.0f );
	}

	float rand01() { return std::uniform_real_distribution< float >( 0.0f, 1.0f )( rng ); }

	static glm::quat alignQuat( glm::vec3 fromDir, glm::vec3 toDir ) {
		glm::vec3 f = glm::normalize( fromDir );
		glm::vec3 t = glm::normalize( toDir );
		float d	    = glm::dot( f, t );
		if ( d > 0.9999f ) return glm::quat( 1.0f, 0.0f, 0.0f, 0.0f );
		if ( d < -0.9999f ) {
			glm::vec3 ax = glm::cross( f, std::abs( f.x ) < 0.8f ? glm::vec3( 1, 0, 0 ) : glm::vec3( 0, 0, 1 ) );
			return glm::angleAxis( 3.1415913f, glm::normalize( ax ) );
		}
		glm::vec3 c = glm::cross( f, t );
		return glm::normalize( glm::quat( 1.0f + d, c.x, c.y, c.z ) );
	}

	static glm::vec3 darbouxVector( const glm::quat& qa, const glm::quat& qb, float len ) {
		glm::quat dq = glm::conjugate( qa ) * qb;
		if ( dq.w < 0.0f ) dq = -dq;
		float invL = 2.0f / std::max( 1e-4f, len );
		return glm::vec3( dq.x, dq.y, dq.z ) * invL;
	}

	int allocNode() {
		if ( !freeNodes.empty() ) {
			int idx = freeNodes.back();
			freeNodes.pop_back();
			nodePool[ idx ]	       = plantNode_t{};
			nodePool[ idx ].active = true;
			return idx;
		}
		if ( nodePool.size() >= MAX_POOLED_NODES ) return -1;
		int idx = int( nodePool.size() );
		nodePool.emplace_back();
		nodePool[ idx ].active = true;
		return idx;
	}

	void freeNode( int idx ) {
		if ( idx < 0 || idx >= int( nodePool.size() ) || !nodePool[ idx ].active ) return;
		int p = nodePool[ idx ].parent;
		if ( p >= 0 && p < int( nodePool.size() ) && nodePool[ p ].active ) {
			auto& ch = nodePool[ p ].children;
			ch.erase( std::remove( ch.begin(), ch.end(), idx ), ch.end() );
		}
		for ( int c : nodePool[ idx ].children ) {
			if ( c >= 0 && c < int( nodePool.size() ) && nodePool[ c ].parent == idx ) {
				nodePool[ c ].parent = -1;
				nodePool[ c ].broken = true;
			}
		}
		nodePool[ idx ].active	= false;
		nodePool[ idx ].parent	= -1;
		nodePool[ idx ].plantId = -1;
		nodePool[ idx ].children.clear();
		freeNodes.push_back( idx );
	}

	const char* seasonName() const {
		if ( yearProgress < 0.25f ) return "SPRING";
		if ( yearProgress < 0.50f ) return "SUMMER";
		if ( yearProgress < 0.75f ) return "AUTUMN";
		return "WINTER";
	}

	float seasonTempFactor() const { return 0.72f + 0.28f * std::sin( ( yearProgress - 0.125f ) * 6.2831853f ); }

	void initEnvironment( uint32_t seed ) {
		rng.seed( seed );
		rocks.clear();
		for ( auto& cell : soilCells )
			cell.clear();
		for ( int i = 0; i < HGRID * HGRID; ++i )
			soilHeight[ i ] = -0.34f;
		for ( int z = 0; z < W_NZ; ++z ) {
			for ( int y = 0; y < W_NY; ++y ) {
				for ( int x = 0; x < W_NX; ++x ) {
					float fx   = float( x ) / float( W_NX - 1 );
					float fy   = float( y ) / float( W_NY - 1 );
					float fz   = float( z ) / float( W_NZ - 1 );
					float vein = 0.5f + 0.5f * std::sin( fx * 9.0f + std::cos( fz * 7.5f ) ) * std::cos( fy * 6.0f + fz * 5.0f );
					waterGrid[ ( z * W_NY + y ) * W_NX + x ]    = std::clamp( ( 1.0f - fy ) * 0.65f + vein * 0.35f, 0.35f, 1.0f );
					nutrientGrid[ ( z * W_NY + y ) * W_NX + x ] = 0.45f + 0.20f * fy;
				}
			}
		}
	}

	void registerSettledSoil( glm::vec3 settledPos, float r, bool isRock ) {
		int gx		  = std::clamp( int( ( settledPos.x + 0.84f ) / 1.68f * float( HGRID ) ), 0, HGRID - 1 );
		int gz		  = std::clamp( int( ( settledPos.z + 0.84f ) / 1.68f * float( HGRID ) ), 0, HGRID - 1 );
		int idx		  = gz * HGRID + gx;
		soilHeight[ idx ] = std::max( soilHeight[ idx ], std::clamp( settledPos.y, -0.37f, 0.05f ) );

		int px = std::clamp( int( ( settledPos.x + 0.85f ) / 1.70f * float( PGRID ) ), 0, PGRID - 1 );
		int pz = std::clamp( int( ( settledPos.z + 0.85f ) / 1.70f * float( PGRID ) ), 0, PGRID - 1 );
		soilCells[ pz * PGRID + px ].push_back( { settledPos, r, isRock } );
		if ( isRock ) rocks.push_back( { settledPos, r } );
	}

	// Raycast directly against settled soil & rock particles so seeds land on actual particles!
	void rebuildSoilCells() {
		for ( auto& c : soilCells )
			c.clear();
		rocks.clear();
		for ( int i = 0; i < HGRID * HGRID; ++i )
			soilHeight[ i ] = -0.36f;
	}
	bool hitSoilParticleRay( glm::vec3 ro, glm::vec3 rd, glm::vec3& outHitPos, bool& outIsRock ) const {
		float bestT = 1e9f;
		glm::vec3 bestP( 0.0f );
		bool hit = false, rockHit = false;
		for ( int st = 0; st <= 48; ++st ) {
			float t	    = 0.05f + float( st ) * 0.09f;
			glm::vec3 p = ro + rd * t;
			if ( std::abs( p.x ) > 0.85f || std::abs( p.z ) > 0.85f || p.y < -0.38f || p.y > 0.30f ) continue;
			int cx = std::clamp( int( ( p.x + 0.85f ) / 1.70f * float( PGRID ) ), 0, PGRID - 1 );
			int cz = std::clamp( int( ( p.z + 0.85f ) / 1.70f * float( PGRID ) ), 0, PGRID - 1 );
			for ( int dz = -1; dz <= 1; ++dz ) {
				int nz = cz + dz;
				if ( nz < 0 || nz >= PGRID ) continue;
				for ( int dx = -1; dx <= 1; ++dx ) {
					int nx = cx + dx;
					if ( nx < 0 || nx >= PGRID ) continue;
					for ( const auto& g : soilCells[ nz * PGRID + nx ] ) {
						glm::vec3 oc = ro - g.pos;
						float b	     = glm::dot( oc, rd );
						if ( g.pos.y > 0.08f ) continue;
						float rad = g.radius * 1.05f;
						float c	  = glm::dot( oc, oc ) - rad * rad;
						float h	  = b * b - c;
						if ( h >= 0.0f ) {
							float th = -b - std::sqrt( h );
							if ( th > 0.0f && th < bestT ) {
								bestT	= th;
								bestP	= ro + rd * th;
								hit	= true;
								rockHit = g.isRock;
							}
						}
					}
				}
			}
			if ( hit ) break;
		}
		if ( hit ) {
			outHitPos = bestP;
			outIsRock = rockHit;
			return true;
		}
		return false;
	}

	float sampleSoilHeight( float x, float z ) const {
		float fx = std::clamp( ( x + 0.84f ) / 1.68f * float( HGRID - 1 ), 0.0f, float( HGRID - 1 ) );
		float fz = std::clamp( ( z + 0.84f ) / 1.68f * float( HGRID - 1 ), 0.0f, float( HGRID - 1 ) );
		int x0 = int( fx ), z0 = int( fz );
		int x1 = std::min( x0 + 1, HGRID - 1 ), z1 = std::min( z0 + 1, HGRID - 1 );
		float tx = fx - float( x0 ), tz = fz - float( z0 );
		float h00 = soilHeight[ z0 * HGRID + x0 ], h10 = soilHeight[ z0 * HGRID + x1 ];
		float h01 = soilHeight[ z1 * HGRID + x0 ], h11 = soilHeight[ z1 * HGRID + x1 ];
		return glm::mix( glm::mix( h00, h10, tx ), glm::mix( h01, h11, tx ), tz );
	}
	float sampleWater( glm::vec3 p ) const {
		int x = std::clamp( int( ( p.x + 0.84f ) / 1.68f * float( W_NX - 1 ) ), 0, W_NX - 1 );
		int y = std::clamp( int( ( p.y + 0.36f ) / 0.42f * float( W_NY - 1 ) ), 0, W_NY - 1 );
		int z = std::clamp( int( ( p.z + 0.84f ) / 1.68f * float( W_NZ - 1 ) ), 0, W_NZ - 1 );
		return waterGrid[ ( z * W_NY + y ) * W_NX + x ];
	}
	void consumeWater( glm::vec3 p, float amount ) {
		int x	 = std::clamp( int( ( p.x + 0.84f ) / 1.68f * float( W_NX - 1 ) ), 0, W_NX - 1 );
		int y	 = std::clamp( int( ( p.y + 0.36f ) / 0.42f * float( W_NY - 1 ) ), 0, W_NY - 1 );
		int z	 = std::clamp( int( ( p.z + 0.84f ) / 1.68f * float( W_NZ - 1 ) ), 0, W_NZ - 1 );
		float& w = waterGrid[ ( z * W_NY + y ) * W_NX + x ];
		w	 = std::max( 0.12f, w - amount );
	}
	void addWater( glm::vec3 p, float amount ) {
		int cx = std::clamp( int( ( p.x + 0.84f ) / 1.68f * float( W_NX - 1 ) ), 0, W_NX - 1 );
		int cy = std::clamp( int( ( p.y + 0.36f ) / 0.42f * float( W_NY - 1 ) ), 0, W_NY - 1 );
		int cz = std::clamp( int( ( p.z + 0.84f ) / 1.68f * float( W_NZ - 1 ) ), 0, W_NZ - 1 );
		for ( int dz = -1; dz <= 1; ++dz ) {
			int z = cz + dz;
			if ( z < 0 || z >= W_NZ ) continue;
			for ( int dy = -1; dy <= 1; ++dy ) {
				int y = cy + dy;
				if ( y < 0 || y >= W_NY ) continue;
				for ( int dx = -1; dx <= 1; ++dx ) {
					int x = cx + dx;
					if ( x < 0 || x >= W_NX ) continue;
					float falloff = ( dx == 0 && dy == 0 && dz == 0 ) ? 0.65f : 0.25f;
					float& w      = waterGrid[ ( z * W_NY + y ) * W_NX + x ];
					w	      = std::min( 1.0f, w + amount * falloff );
				}
			}
		}
	}
	float sampleNutrients( glm::vec3 p ) const {
		int x = std::clamp( int( ( p.x + 0.84f ) / 1.68f * float( W_NX - 1 ) ), 0, W_NX - 1 );
		int y = std::clamp( int( ( p.y + 0.36f ) / 0.42f * float( W_NY - 1 ) ), 0, W_NY - 1 );
		int z = std::clamp( int( ( p.z + 0.84f ) / 1.68f * float( W_NZ - 1 ) ), 0, W_NZ - 1 );
		return nutrientGrid[ ( z * W_NY + y ) * W_NX + x ];
	}
	void diffuseSoilMoisture( float dt ) {
		static float nextGrid[ W_NX * W_NY * W_NZ ];
		const float rate = std::min( 0.32f, 1.80f * dt );
		for ( int z = 0; z < W_NZ; ++z ) {
			for ( int y = 0; y < W_NY; ++y ) {
				for ( int x = 0; x < W_NX; ++x ) {
					int idx = ( z * W_NY + y ) * W_NX + x;
					float c = waterGrid[ idx ], delta = 0.0f;
					if ( x > 0 ) delta += ( waterGrid[ idx - 1 ] - c );
					if ( x + 1 < W_NX ) delta += ( waterGrid[ idx + 1 ] - c );
					if ( z > 0 ) delta += ( waterGrid[ idx - W_NX * W_NY ] - c );
					if ( z + 1 < W_NZ ) delta += ( waterGrid[ idx + W_NX * W_NY ] - c );
					if ( y + 1 < W_NY ) delta += ( waterGrid[ idx + W_NX ] - c ) * 1.45f;
					if ( y > 0 ) delta += ( waterGrid[ idx - W_NX ] - c ) * 0.75f;
					nextGrid[ idx ] = std::clamp( c + delta * ( rate / 6.0f ), 0.12f, 1.0f );
				}
			}
		}
		std::memcpy( waterGrid, nextGrid, sizeof( waterGrid ) );
	}
	glm::vec3 waterGradient( glm::vec3 p ) const {
		const float e = 0.045f;
		return glm::vec3( sampleWater( p + glm::vec3( e, 0, 0 ) ) - sampleWater( p - glm::vec3( e, 0, 0 ) ),
				  sampleWater( p + glm::vec3( 0, e, 0 ) ) - sampleWater( p - glm::vec3( 0, e, 0 ) ),
				  sampleWater( p + glm::vec3( 0, 0, e ) ) - sampleWater( p - glm::vec3( 0, 0, e ) ) );
	}
	void clearAll( uint32_t seed ) {
		if ( nodePool.capacity() < MAX_POOLED_NODES ) nodePool.reserve( MAX_POOLED_NODES );
		nodePool.clear();
		freeNodes.clear();
		plants.clear();
		seeds.clear();
		rainDrops.clear();
		activeSoilPushes.clear();
		rebuildBranchGrid();
		std::memset( grassGrid, 0, sizeof( grassGrid ) );
		grassBlades.clear();
		pendingSoilParticles.clear();
		gpuCapsules.clear();
		gpuLeafVerts.clear();
		gpuOverlayLines.clear();
		timeOfDay    = 0.34f;
		yearProgress = 0.12f;
		raining	     = true;
		rainTimer    = 0.0f;
		initEnvironment( seed );
	}
	// grassMode: false = Tree Seed (broadleaf/conifer), true = Grass Seed (single-blade / wheat-head)
	void shootSeedDirect( glm::vec3 origin, glm::vec3 dir, uint32_t seed, int seedMode = 0 ) {
		bool grassMode = ( seedMode > 0 );
		std::mt19937 gRng( seed );
		auto u = [ & ]( float a, float b ) { return std::uniform_real_distribution< float >( a, b )( gRng ); };
		seedGenetics_t genes{};
		if ( grassMode ) {
			genes.species	   = ( seedMode == 1 ) ? 4 : 3;
			genes.vigor	   = u( 0.72f, 1.50f );
			genes.branchSpread = u( 0.25f, 0.65f );
			genes.segScale	   = u( 0.90f, 1.25f );
			genes.rootBias	   = u( 1.00f, 1.45f );
			genes.leafScale	   = u( 0.95f, 1.35f );
			genes.hueShift	   = u( -0.10f, 0.12f );
		} else {
			int archetype = int( seed % 4u );
			if ( archetype == 0 ) { // Broadleaf Spreading Oak
				genes.species	   = 0;
				genes.vigor	   = 1.35f;
				genes.branchSpread = 0.88f;
				genes.segScale	   = 0.72f;
				genes.rootBias	   = 1.25f;
				genes.leafScale	   = 1.30f;
				genes.hueShift	   = 0.04f;
			} else if ( archetype == 1 ) { // Tall Alpine Conifer Spire
				genes.species	   = 1;
				genes.vigor	   = 1.40f;
				genes.branchSpread = 0.55f;
				genes.segScale	   = 1.18f;
				genes.rootBias	   = 1.10f;
				genes.leafScale	   = 1.20f;
				genes.hueShift	   = -0.06f;
			} else if ( archetype == 2 ) { // Multi-Strand Gnarled Banyan/Willow
				genes.species	   = 0;
				genes.vigor	   = 1.45f;
				genes.branchSpread = 1.05f;
				genes.segScale	   = 1.05f;
				genes.rootBias	   = 1.40f;
				genes.leafScale	   = 1.35f;
				genes.hueShift	   = 0.10f;
			} else { // Tall Upright Birch
				genes.species	   = 0;
				genes.vigor	   = 1.30f;
				genes.branchSpread = 0.42f;
				genes.segScale	   = 1.25f;
				genes.rootBias	   = 1.00f;
				genes.leafScale	   = 0.72f;
				genes.hueShift	   = 0.14f;
			}
		}
		glm::vec3 d = glm::normalize( dir );
		seeds.push_back( { origin + d * 0.08f, d, 5.4f, genes, seed, true } );
	}
	void computeOrthoFrame( plantNode_t& s, glm::vec3 refU ) {
		refU -= s.dir * glm::dot( refU, s.dir );
		if ( glm::length( refU ) < 1e-4f )
			refU = glm::cross( s.dir, std::abs( s.dir.z ) < 0.9f ? glm::vec3( 0, 0, 1 ) : glm::vec3( 1, 0, 0 ) );
		refU	       = glm::normalize( refU );
		glm::vec3 refV = glm::cross( s.dir, refU );
		float c = std::cos( s.twistAngle ), sn = std::sin( s.twistAngle );
		s.uAxis = refU * c + refV * sn;
		s.vAxis = -refU * sn + refV * c;
		glm::mat3 basis( s.uAxis, s.dir, s.vAxis );
		s.q = glm::normalize( glm::quat_cast( basis ) );
	}

	glm::vec3 nodeBarkColor( const plantRecord_t& pl, bool isRoot, int depth ) const {
		float t = std::min( 1.0f, float( depth ) / 14.0f ), h = pl.genes.hueShift;
		if ( isRoot ) return glm::mix( glm::vec3( 0.52f, 0.36f, 0.18f ), glm::vec3( 0.72f, 0.56f, 0.32f ), t );
		if ( pl.genes.species == 2 || pl.genes.species == 4 )
			return glm::mix( glm::vec3( 0.22f + h * 0.2f, 0.54f, 0.14f ), glm::vec3( 0.42f + h * 0.2f, 0.76f, 0.22f ), t );
		if ( pl.genes.species == 3 )
			return glm::mix( glm::vec3( 0.34f + h * 0.2f, 0.58f, 0.16f ), glm::vec3( 0.86f + h * 0.15f, 0.74f, 0.24f ), t );
		if ( pl.genes.species == 1 )
			return glm::mix( glm::vec3( 0.24f + h * 0.2f, 0.14f, 0.08f ), glm::vec3( 0.40f + h * 0.2f, 0.24f, 0.13f ), t );
		return glm::mix( glm::vec3( 0.30f + h * 0.25f, 0.20f, 0.11f ), glm::vec3( 0.48f + h * 0.25f, 0.34f, 0.19f ), t );
	}

	int addPooledNode( int plantId, int parentIdx, bool isRoot, glm::vec3 pos, glm::vec3 dir, float twist, bool isLeader = false ) {
		int idx = allocNode();
		if ( idx < 0 ) return -1;
		plantNode_t& n = nodePool[ idx ];
		const auto& pl = plants[ plantId ];
		bool isGrass   = ( pl.genes.species >= 2 );
		n.plantId      = plantId;
		n.parent       = parentIdx;
		n.isRoot       = isRoot;
		n.isTip	       = true;
		n.isLeader     = isLeader;
		n.depth	       = ( parentIdx >= 0 ) ? nodePool[ parentIdx ].depth + 1 : 0;
		n.pos = n.prevPos = n.restPos = pos;
		n.dir			      = glm::normalize( dir );
		n.twistAngle		      = ( parentIdx >= 0 ? nodePool[ parentIdx ].twistAngle : 0.0f ) + twist;
		float baseR		      = isGrass ? ( isRoot ? 0.0014f : 0.0018f ) : ( isRoot ? 0.0014f : 0.0017f );
		n.radius		      = std::max( 0.0008f, baseR - float( n.depth ) * ( isGrass ? 0.00014f : 0.00012f ) );
		n.restLen		      = ( parentIdx >= 0 ) ? std::max( 0.004f, glm::distance( nodePool[ parentIdx ].restPos, pos ) ) : 0.018f;
		n.bendStiff		      = isGrass ? 0.38f : ( isRoot ? 0.65f : 0.84f );
		n.maxStrain		      = isGrass ? 2.4f : 1.85f;
		n.water			      = ( parentIdx >= 0 ) ? nodePool[ parentIdx ].water : 0.90f;
		n.glucose		      = ( parentIdx >= 0 ) ? nodePool[ parentIdx ].glucose : 0.90f;
		n.color			      = nodeBarkColor( pl, isRoot, n.depth );
		computeOrthoFrame( n, ( parentIdx >= 0 ) ? nodePool[ parentIdx ].uAxis : glm::vec3( 1, 0, 0 ) );
		if ( parentIdx >= 0 ) {
			n.restDarboux		    = darbouxVector( nodePool[ parentIdx ].q, n.q, n.restLen );
			nodePool[ parentIdx ].isTip = false;
			nodePool[ parentIdx ].children.push_back( idx );
			if ( isRoot ) {
				activeSoilPushes.push_back( { nodePool[ parentIdx ].pos, pos, 0.028f, 160.0f } );
			}
		}
		int parentPart = ( parentIdx >= 0 ) ? nodePool[ parentIdx ].xpbdParticle : -1;
		float invM     = isRoot ? 0.65f : std::max( 0.18f, 0.55f - float( n.depth ) * 0.025f );
		if ( pl.genes.species != 4 )
			pendingPlantParticles.push_back( { idx, parentPart, pos, n.radius, invM, n.restLen, isRoot ? 0.55f : 0.45f, isRoot } );
		plants[ plantId ].nodeCount++;
		return idx;
	}

	void plantSeedAt( glm::vec3 hitPos, glm::vec3 impactDir, const seedGenetics_t& genes, uint32_t seed ) {
		rng.seed( seed );
		int livingCnt = 0, oldestPid = -1;
		for ( int i = 0; i < int( plants.size() ); ++i ) {
			if ( plants[ i ].active && !plants[ i ].dead ) {
				livingCnt++;
				if ( oldestPid < 0 ) oldestPid = i;
			}
		}
		if ( genes.species != 4 && livingCnt >= 6 && oldestPid >= 0 ) {
			plants[ oldestPid ].dead = true;
			for ( int i = 0; i < int( nodePool.size() ); ++i ) {
				if ( nodePool[ i ].active && nodePool[ i ].plantId == oldestPid ) {
					nodePool[ i ].broken = true;
					nodePool[ i ].parent = -1;
					nodePool[ i ].children.clear();
				}
			}
		}
		int plantId = int( plants.size() );
		plantRecord_t pl{};
		pl.genes = genes;
		// Anchor root collar directly inside the hit soil particle surface
		pl.collarPos = glm::vec3( std::clamp( hitPos.x, -0.78f, 0.78f ), hitPos.y - 0.008f, std::clamp( hitPos.z, -0.78f, 0.78f ) );
		plants.push_back( pl );
		glm::vec3 impEnd = pl.collarPos + glm::normalize( impactDir ) * 0.025f;
		activeSoilPushes.push_back( { hitPos + glm::vec3( 0.0f, 0.02f, 0.0f ), impEnd, 0.048f, 240.0f } );

		int collarIdx			 = addPooledNode( plantId, -1, false, pl.collarPos, glm::vec3( 0, 1, 0 ), 0.0f, true );
		plants[ plantId ].rootCollarNode = collarIdx;

		if ( genes.species == 4 ) {
			for ( int b = 0; b < 5; ++b ) {
				float a = rand01() * 6.283185f, r = rand01() * 0.016f;
				glm::vec3 gp( std::clamp( pl.collarPos.x + std::cos( a ) * r, -0.80f, 0.80f ), hitPos.y + 0.0075f,
					      std::clamp( pl.collarPos.z + std::sin( a ) * r, -0.80f, 0.80f ) );
				grassBlades.push_back( { gp, 0.006f, rand01() * 6.28f, 1.0f, 0 } );
			}
			return;
		}
		if ( genes.species == 2 ) {
			// Single-bladed grass: 1 slender curved shoot + shallow fibrous root
			glm::vec3 shootDir = glm::normalize( glm::vec3( ( rand01() - 0.5f ) * 0.24f, 1.0f, ( rand01() - 0.5f ) * 0.24f ) );
			addPooledNode( plantId, collarIdx, false, pl.collarPos + shootDir * 0.016f, shootDir, 0.08f, true );
			addPooledNode( plantId, collarIdx, true, pl.collarPos + glm::vec3( 0.0f, -0.015f, 0.0f ), glm::vec3( 0.0f, -1.0f, 0.0f ),
				       0.1f, true );
		} else if ( genes.species == 3 ) {
			// Multi-bladed wheat grass: 3 tillers fanning out + 2 shallow anti-erosion roots
			for ( int b = 0; b < 3; ++b ) {
				float a	     = float( b ) * 2.094395f + rand01() * 0.5f;
				glm::vec3 sd = glm::normalize( glm::vec3( std::cos( a ) * 0.24f, 1.0f, std::sin( a ) * 0.24f ) );
				addPooledNode( plantId, collarIdx, false, pl.collarPos + sd * 0.015f, sd, 0.10f * float( b ), b == 0 );
			}
			for ( int r = 0; r < 2; ++r ) {
				float a	     = float( r ) * 3.14159f + rand01() * 0.8f;
				glm::vec3 rd = glm::normalize( glm::vec3( std::cos( a ) * 0.45f, -1.0f, std::sin( a ) * 0.45f ) );
				addPooledNode( plantId, collarIdx, true, pl.collarPos + rd * 0.015f, rd, -0.15f, r == 0 );
			}
		} else {
			// Trees (species 0 & 1): sturdy taproot + upward leader shoot
			glm::vec3 shootDir = glm::normalize( glm::vec3( ( rand01() - 0.5f ) * 0.06f, 1.0f, ( rand01() - 0.5f ) * 0.06f ) );
			addPooledNode( plantId, collarIdx, false, pl.collarPos + shootDir * 0.022f, shootDir, 0.14f, true );
			addPooledNode( plantId, collarIdx, true, pl.collarPos + glm::vec3( 0.0f, -0.022f, 0.0f ), glm::vec3( 0.0f, -1.0f, 0.0f ),
				       -0.14f, true );
		}
	}

	void pushSubtreePooled( int idx, glm::vec3 delta ) {
		if ( idx < 0 || !nodePool[ idx ].active || nodePool[ idx ].broken ) return;
		plantNode_t& n	  = nodePool[ idx ];
		const auto& pl	  = plants[ n.plantId ];
		glm::vec3 oldRest = n.restPos, nextRest = oldRest + delta;
		nextRest.x = std::clamp( nextRest.x, -0.82f, 0.82f );
		nextRest.z = std::clamp( nextRest.z, -0.82f, 0.82f );
		nextRest.y =
		    n.isRoot ? std::clamp( nextRest.y, -0.365f, pl.collarPos.y - 0.002f ) : std::clamp( nextRest.y, pl.collarPos.y + 0.004f, 0.72f );
		glm::vec3 actual = nextRest - oldRest;
		n.restPos	 = nextRest;
		n.pos += actual;
		n.prevPos += actual;
		for ( int c : n.children )
			pushSubtreePooled( c, actual );
	}

	bool subdividePooledNode( int childIdx ) {
		if ( childIdx < 0 || !nodePool[ childIdx ].active || nodePool[ childIdx ].broken || nodePool[ childIdx ].isRoot ) return false;
		int pIdx = nodePool[ childIdx ].parent;
		if ( pIdx < 0 || !nodePool[ pIdx ].active || nodePool[ childIdx ].divisions >= 3 ) return false;

		glm::vec3 pPos = nodePool[ pIdx ].pos, cPos = nodePool[ childIdx ].pos;
		glm::vec3 seg = cPos - pPos;
		float len     = glm::length( seg );
		if ( len < 0.009f ) return false;

		glm::vec3 dir = seg / len;
		glm::vec3 bow =
		    ( nodePool[ childIdx ].uAxis * ( rand01() - 0.5f ) + nodePool[ childIdx ].vAxis * ( rand01() - 0.5f ) ) * ( len * 0.10f );
		pushSubtreePooled( childIdx, dir * ( len * 0.26f ) );

		int midIdx = allocNode();
		if ( midIdx < 0 ) return false;

		int plantId = nodePool[ childIdx ].plantId, depth = nodePool[ childIdx ].depth, divs = nodePool[ childIdx ].divisions + 1;
		bool isRoot = nodePool[ childIdx ].isRoot, isLeader = nodePool[ childIdx ].isLeader;
		glm::vec3 midPos = pPos + ( nodePool[ childIdx ].restPos - pPos ) * 0.5f + bow;
		glm::vec3 midDir = glm::normalize( midPos - pPos );
		float midTwist	 = 0.5f * ( nodePool[ pIdx ].twistAngle + nodePool[ childIdx ].twistAngle );
		glm::vec3 pU	 = nodePool[ pIdx ].uAxis;

		plantNode_t& mid = nodePool[ midIdx ];
		mid.plantId	 = plantId;
		mid.parent	 = pIdx;
		mid.isRoot	 = isRoot;
		mid.isTip	 = false;
		mid.isLeader	 = isLeader;
		mid.depth	 = depth;
		mid.divisions	 = divs;
		mid.pos = mid.prevPos = mid.restPos = midPos;
		mid.dir				    = midDir;
		mid.twistAngle			    = midTwist;
		mid.radius			    = 0.5f * ( nodePool[ pIdx ].radius + nodePool[ childIdx ].radius );
		mid.restLen			    = std::max( 0.004f, glm::distance( pPos, midPos ) );
		mid.bendStiff			    = nodePool[ childIdx ].bendStiff;
		mid.maxStrain			    = nodePool[ childIdx ].maxStrain;
		mid.water			    = 0.5f * ( nodePool[ pIdx ].water + nodePool[ childIdx ].water );
		mid.glucose			    = 0.5f * ( nodePool[ pIdx ].glucose + nodePool[ childIdx ].glucose );
		mid.color			    = nodeBarkColor( plants[ plantId ], isRoot, depth );
		computeOrthoFrame( mid, pU );
		mid.restDarboux = darbouxVector( nodePool[ pIdx ].q, mid.q, mid.restLen );
		mid.children.push_back( childIdx );

		for ( int& pc : nodePool[ pIdx ].children )
			if ( pc == childIdx ) {
				pc = midIdx;
				break;
			}
		nodePool[ childIdx ].parent    = midIdx;
		nodePool[ childIdx ].divisions = divs;
		nodePool[ childIdx ].restLen   = std::max( 0.004f, glm::distance( midPos, nodePool[ childIdx ].restPos ) );
		nodePool[ childIdx ].dir       = glm::normalize( nodePool[ childIdx ].restPos - midPos );
		computeOrthoFrame( nodePool[ childIdx ], nodePool[ midIdx ].uAxis );
		nodePool[ childIdx ].restDarboux = darbouxVector( mid.q, nodePool[ childIdx ].q, nodePool[ childIdx ].restLen );

		plants[ plantId ].nodeCount++;
		if ( isRoot ) activeSoilPushes.push_back( { pPos, nodePool[ childIdx ].restPos, 0.028f, 160.0f } );
		return true;
	}

	// Pipe-model & strand-bundle thickening (Li et al. 2024: each tip contributes a strand running down to the root)
	int updatePipeThickening( int idx ) {
		if ( idx < 0 || !nodePool[ idx ].active ) return 0;
		int tips = nodePool[ idx ].isTip ? 1 : 0;
		for ( int c : nodePool[ idx ].children )
			tips += updatePipeThickening( c );
		nodePool[ idx ].strandCount = std::max( 1, tips );
		const auto& pl		    = plants[ nodePool[ idx ].plantId ];
		bool isGrass		    = ( pl.genes.species >= 2 );
		float baseR	       = isGrass ? ( nodePool[ idx ].isRoot ? 0.0012f : 0.0016f ) : ( nodePool[ idx ].isRoot ? 0.0024f : 0.0028f );
		float maxR	       = isGrass ? 0.0028f : 0.0085f;
		nodePool[ idx ].radius = std::min( maxR, baseR * std::pow( float( nodePool[ idx ].strandCount ), isGrass ? 0.18f : 0.36f ) );
		nodePool[ idx ].bendStiff =
		    isGrass ? 0.38f : std::min( 0.96f, 0.64f + 0.08f * std::log2( float( nodePool[ idx ].strandCount ) + 1.0f ) );
		return tips;
	}
	void growPlantStep( int plantId ) {
		plantRecord_t& pl = plants[ plantId ];
		int maxNodes	  = ( pl.genes.species == 4 ) ? 18 : ( ( pl.genes.species >= 2 ) ? 85 : 4500 );
		if ( !pl.active || pl.nodeCount >= maxNodes ) return;
		if ( pl.waterPool < 0.001f || pl.glucosePool < 0.001f ) return;
		std::vector< int > cand;
		cand.reserve( pl.nodeCount );
		int rootNodes = 0, shootNodes = 0;
		for ( int i = 0; i < int( nodePool.size() ); ++i ) {
			if ( nodePool[ i ].active && nodePool[ i ].plantId == plantId && !nodePool[ i ].broken ) {
				cand.push_back( i );
				if ( nodePool[ i ].isRoot )
					rootNodes++;
				else
					shootNodes++;
			}
		}
		int maxRootBudget = ( pl.genes.species >= 2 ) ? 12 : 160;
		bool changed	  = false;
		if ( pl.genes.species < 2 ) {
			for ( int idx : cand ) {
				if ( pl.nodeCount >= maxNodes ) break;
				if ( nodePool[ idx ].parent >= 0 && nodePool[ idx ].divisions < 1 && rand01() < 0.04f * pl.genes.vigor ) {
					if ( subdividePooledNode( idx ) ) {
						pl.glucosePool -= 0.0002f;
						changed = true;
					}
				}
			}
		}
		for ( int idx : cand ) {
			if ( pl.nodeCount >= maxNodes ) break;
			if ( !nodePool[ idx ].active || nodePool[ idx ].broken || nodePool[ idx ].parent < 0 ) continue;
			int depth    = nodePool[ idx ].depth;
			int maxDepth = ( pl.genes.species == 4 ) ? 4 : ( ( pl.genes.species >= 2 ) ? 9 : 28 );
			if ( depth >= maxDepth ) continue;
			bool isRoot = nodePool[ idx ].isRoot, isTip = nodePool[ idx ].isTip, isLeader = nodePool[ idx ].isLeader;
			glm::vec3 sPos = nodePool[ idx ].pos, sDir = nodePool[ idx ].dir, sU = nodePool[ idx ].uAxis, sV = nodePool[ idx ].vAxis;
			if ( isRoot ) {
				if ( rootNodes >= maxRootBudget ) continue;
				// Grass roots stay shallow & fibrous to bind topsoil; tree roots go deep & wide
				int maxRootDepth = ( pl.genes.species >= 2 ) ? 3 : 12;
				if ( depth >= maxRootDepth ) continue;
				bool canTip  = isTip && ( rand01() < 0.36f * pl.genes.rootBias );
				bool canFork = isTip && depth >= 1 && ( rand01() < ( pl.genes.species >= 2 ? 0.32f : 0.24f ) );
				if ( !canTip && !canFork ) continue;
				int branches = canFork ? 2 : 1;
				for ( int b = 0; b < branches; ++b ) {
					float ang	= float( b ) * 3.14159f + ( rand01() - 0.5f ) * 1.8f;
					glm::vec3 rad	= sU * std::cos( ang ) + sV * std::sin( ang );
					glm::vec3 hGrad = waterGradient( sPos );
					glm::vec3 hDir	= ( glm::length( hGrad ) > 1e-4f ) ? glm::normalize( hGrad ) : glm::vec3( 0.0f, -0.5f, 0.0f );
					glm::vec3 avoid( 0.0f );
					for ( const auto& rk : rocks ) {
						glm::vec3 diff = sPos - rk.pos;
						float d	       = glm::length( diff );
						if ( d < rk.radius + 0.042f && d > 1e-4f )
							avoid += ( diff / d ) * ( 1.8f * ( 1.0f - d / ( rk.radius + 0.042f ) ) );
					}
					float downPull = ( pl.genes.species >= 2 ) ? -0.18f : -0.36f * pl.genes.rootBias;
					glm::vec3 nd   = glm::normalize( sDir * 1.15f + rad * ( branches > 1 ? 0.58f : 0.28f ) + hDir * 0.45f +
									 glm::vec3( 0.0f, downPull, 0.0f ) + avoid );
					float segLen   = ( ( pl.genes.species >= 2 ) ? 0.014f : 0.014f ) * pl.genes.segScale;
					float minRootY = ( pl.genes.species >= 2 ) ? ( pl.collarPos.y - 0.055f ) : -0.36f;
					glm::vec3 np   = glm::clamp( sPos + nd * segLen, glm::vec3( -0.80f, minRootY, -0.80f ),
								     glm::vec3( 0.80f, pl.collarPos.y - 0.003f, 0.80f ) );
					if ( glm::distance( np, sPos ) > 0.005f && glm::distance( np, sPos ) <= 0.095f ) {
						addPooledNode( plantId, idx, true, np, np - sPos, -0.20f * ( rand01() - 0.35f ), isLeader && b == 0 );
						pl.glucosePool -= 0.00003f;
						changed = true;
					}
				}
			} else if ( pl.genes.species >= 2 ) {
				// Grass shoot elongation (single-blade or multi-blade wheat stalks arching gracefully)
				if ( isTip && rand01() < 0.48f * pl.genes.vigor ) {
					float arch = float( depth ) * 0.11f;
					glm::vec3 bendOut =
					    glm::normalize( glm::vec3( sDir.x, 0.0f, sDir.z ) + sU * 0.35f + glm::vec3( 1e-4f, 0.0f, 0.0f ) );
					glm::vec3 nd =
					    glm::normalize( sDir * 0.86f + bendOut * arch + glm::vec3( 0.0f, 0.28f - arch * 0.35f, 0.0f ) );
					float segLen = ( pl.genes.species == 4 ? 0.0065f : 0.014f ) * pl.genes.segScale;
					glm::vec3 np = sPos + nd * segLen;
					if ( np.y < pl.collarPos.y + ( pl.genes.species == 4 ? 0.032f : 0.18f ) ) {
						addPooledNode( plantId, idx, false, np, nd, 0.08f, isLeader );
						pl.glucosePool -= 0.0001f;
						changed = true;
					}
				}
			} else if ( pl.genes.species == 1 ) {
				// Conifer: strong excurrent trunk + whorled lateral tiers
				if ( isLeader && isTip && rand01() < 0.45f * pl.genes.vigor ) {
					glm::vec3 photo = ( sunIntensity > 0.1f ) ? sunDir * 0.18f : glm::vec3( 0.0f );
					glm::vec3 d	= glm::normalize( sDir + photo +
									  glm::vec3( ( rand01() - 0.5f ) * 0.08f, 0.52f, ( rand01() - 0.5f ) * 0.08f ) );
					glm::vec3 np	= sPos + d * ( 0.018f * pl.genes.segScale );
					if ( np.y < 1.15f ) {
						addPooledNode( plantId, idx, false, np, d, 0.14f, true );
						pl.glucosePool -= 0.0002f;
						changed = true;
					}
					if ( depth >= 2 && depth <= 25 ) {
						int whorl     = 2 + int( rand01() * 2.0f );
						float baseAng = rand01() * 6.283185f;
						for ( int w = 0; w < whorl; ++w ) {
							float a	      = baseAng + float( w ) * ( 6.283185f / float( whorl ) );
							glm::vec3 rad = sU * std::cos( a ) + sV * std::sin( a );
							glm::vec3 bd  = glm::normalize( rad * ( 0.72f + 0.35f * pl.genes.branchSpread ) +
											glm::vec3( 0.0f, -0.06f + 0.16f * rand01(), 0.0f ) );
							glm::vec3 bnp = sPos + bd * ( 0.018f * pl.genes.segScale );
							if ( bnp.y > pl.collarPos.y + 0.012f )
								addPooledNode( plantId, idx, false, bnp, bd, 0.18f, false );
						}
					}
				} else if ( !isLeader && isTip && depth <= 26 && rand01() < 0.34f * pl.genes.vigor ) {
					int fork = ( rand01() < 0.18f ) ? 2 : 1;
					for ( int b = 0; b < fork; ++b ) {
						float a	      = ( b == 0 ? -0.45f : 0.45f ) + ( rand01() - 0.5f ) * 0.4f;
						glm::vec3 rad = sU * std::cos( a ) + sV * std::sin( a );
						glm::vec3 bd  = glm::normalize( sDir * 0.85f + rad * ( 0.32f + 0.30f * pl.genes.branchSpread ) +
										glm::vec3( 0.0f, 0.05f, 0.0f ) );
						glm::vec3 np  = glm::clamp( sPos + bd * ( 0.015f * pl.genes.segScale ),
									    glm::vec3( -0.82f, pl.collarPos.y + 0.012f, -0.82f ),
									    glm::vec3( 0.82f, 1.15f, 0.82f ) );
						if ( glm::distance( np, sPos ) > 0.005f && glm::distance( np, sPos ) <= 0.095f ) {
							addPooledNode( plantId, idx, false, np, np - sPos, 0.16f, false );
							pl.glucosePool -= 0.00003f;
							changed = true;
						}
					}
				}
			} else {
				// Broadleaf decurrent tree: forked boughs + adventitious lateral buds
				bool canTip = isTip && ( rand01() < 0.44f * pl.genes.vigor );
				bool canBud = ( !isTip && nodePool[ idx ].children.size() == 1 && depth >= 2 && depth <= 25 && rand01() < 0.05f );
				if ( !canTip && !canBud ) continue;
				int bCount = canBud ? 1 : ( ( depth >= 2 && depth <= 24 && rand01() < 0.24f ) ? 2 : 1 );
				for ( int b = 0; b < bCount; ++b ) {
					float ang    = canBud ? rand01() * 6.283185f : ( float( b ) * 3.14159f + ( rand01() - 0.5f ) * 1.5f );
					float spread = ( canBud ? ( 0.65f + 0.25f * rand01() ) : ( bCount > 1 ? 0.54f : 0.24f ) ) *
						       ( 0.65f + 0.65f * pl.genes.branchSpread );
					glm::vec3 rad	= sU * std::cos( ang ) + sV * std::sin( ang );
					glm::vec3 photo = ( sunIntensity > 0.1f ) ? sunDir * 0.22f : glm::vec3( 0.0f );
					glm::vec3 trop	= glm::vec3( 0.0f, depth <= 2 ? 0.58f : 0.06f, 0.0f ) + photo;
					glm::vec3 nd	= glm::normalize( sDir * ( canBud ? 0.52f : 0.84f ) + rad * spread + trop );
					float segLen	= 0.018f * pl.genes.segScale;
					int bx		= std::clamp( int( ( sPos.x + 0.85f ) / 1.70f * BGRID ), 0, BGRID - 1 ),
					    by		= std::clamp( int( ( sPos.y + 0.35f ) / 1.55f * BGRID ), 0, BGRID - 1 ),
					    bz		= std::clamp( int( ( sPos.z + 0.85f ) / 1.70f * BGRID ), 0, BGRID - 1 );
					if ( branchGrid[ ( bz * BGRID + by ) * BGRID + bx ] >= 3u ) continue;
					glm::vec3 avoidB( 0.0f );
					for ( int dz = -1; dz <= 1; ++dz )
						for ( int dy = -1; dy <= 1; ++dy )
							for ( int dx = -1; dx <= 1; ++dx ) {
								if ( !dx && !dy && !dz ) continue;
								int nx	       = std::clamp( bx + dx, 0, BGRID - 1 ),
								    ny	       = std::clamp( by + dy, 0, BGRID - 1 ),
								    nz	       = std::clamp( bz + dz, 0, BGRID - 1 );
								int nCell      = ( nz * BGRID + ny ) * BGRID + nx;
								uint16_t own   = branchOwner[ nCell ];
								bool otherTree = ( own != 0u && own != uint16_t( plantId + 1 ) );
								avoidB -= glm::vec3( float( dx ), float( dy ) * 0.4f, float( dz ) ) *
									  float( branchGrid[ nCell ] ) * ( otherTree ? 0.55f : 0.16f );
							}
					nd	     = glm::normalize( nd + avoidB );
					glm::vec3 np = glm::clamp( sPos + nd * segLen, glm::vec3( -0.82f, pl.collarPos.y + 0.012f, -0.82f ),
								   glm::vec3( 0.82f, 1.15f, 0.82f ) );
					if ( glm::distance( np, sPos ) > 0.005f && glm::distance( np, sPos ) <= 0.095f ) {
						addPooledNode( plantId, idx, false, np, np - sPos, 0.22f * ( rand01() - 0.35f ), isLeader && b == 0 );
						pl.glucosePool -= 0.00003f;
						changed = true;
					}
				}
			}
		}
		if ( changed && pl.rootCollarNode >= 0 ) updatePipeThickening( pl.rootCollarNode );
	}
	void update( float dt, glm::vec3 camPos, float camYaw, float camPitch, bool upKey, bool downKey, bool leftKey, bool rightKey ) {
		dt = std::min( dt, 0.033f );
		activeSoilPushes.clear();

		timeOfDay += dt * 0.011f;
		if ( timeOfDay >= 1.0f ) timeOfDay -= 1.0f;
		yearProgress += dt * 0.0040f;
		if ( yearProgress >= 1.0f ) yearProgress -= 1.0f;
		float sunAz  = timeOfDay * 6.2831853f;
		float sunEl  = std::sin( ( timeOfDay - 0.25f ) * 6.2831853f );
		sunDir	     = glm::normalize( glm::vec3( std::cos( sunAz ) * 0.65f, std::max( -0.95f, sunEl ), std::sin( sunAz ) * 0.65f ) );
		sunIntensity = std::clamp( sunEl * 1.45f, 0.0f, 1.0f );

		rainTimer += dt;
		if ( !raining ) rainDrops.clear();

		float soilTopAvg = 0.0f;
		for ( int i = 0; i < HGRID * HGRID; ++i )
			soilTopAvg += soilHeight[ i ];
		soilTopAvg /= float( HGRID * HGRID );
		bool terrainReady = ( soilTopAvg > -0.355f );

		if ( terrainReady && raining && rainDrops.size() < 260 ) {
			for ( int k = 0; k < 4; ++k ) {
				glm::vec3 rp( ( rand01() - 0.5f ) * 1.56f, 0.48f + rand01() * 0.16f, ( rand01() - 0.5f ) * 1.56f );
				glm::vec3 rv( ( rand01() - 0.5f ) * 0.08f, -1.65f - rand01() * 0.45f, ( rand01() - 0.5f ) * 0.08f );
				rainDrops.push_back( { rp, rv, 0.16f, true } );
			}
		}
		for ( auto& d : rainDrops ) {
			if ( !d.active ) continue;
			d.pos += d.vel * dt;
			float groundY = sampleSoilHeight( d.pos.x, d.pos.z );
			if ( d.pos.y <= groundY ) {
				addWater( glm::vec3( d.pos.x, groundY - 0.02f, d.pos.z ), d.moisture );
				activeSoilPushes.push_back(
				    { d.pos + glm::vec3( 0, 0.015f, 0 ), d.pos - glm::vec3( 0, 0.015f, 0 ), 0.024f, 115.0f } );
				d.active = false;
			} else if ( std::abs( d.pos.x ) > 0.86f || std::abs( d.pos.z ) > 0.86f || d.pos.y < -0.38f )
				d.active = false;
		}
		rainDrops.erase( std::remove_if( rainDrops.begin(), rainDrops.end(), []( const rainDrop_t& d ) { return !d.active; } ),
				 rainDrops.end() );
		diffuseSoilMoisture( dt );
		if ( false && !grassBlades.empty() ) {
			size_t curN = grassBlades.size();
			for ( size_t gi = 0; gi < curN; ++gi ) {
				auto& gb = grassBlades[ gi ];
				gb.h	 = std::min( 0.018f * gb.shade, gb.h + 0.012f * dt * gb.shade );
				if ( gb.h > 0.010f && grassBlades.size() < 65536 && rand01() < 6.5f * dt * gb.shade ) {
					float a = rand01() * 6.283185f, dist = 0.014f + rand01() * 0.032f;
					float sx = std::clamp( gb.pos.x + std::cos( a ) * dist, -0.81f, 0.81f ),
					      sz = std::clamp( gb.pos.z + std::sin( a ) * dist, -0.81f, 0.81f );
					int gx	 = std::clamp( int( ( sx + 0.85f ) / 1.70f * GGRID ), 0, GGRID - 1 ),
					    gz	 = std::clamp( int( ( sz + 0.85f ) / 1.70f * GGRID ), 0, GGRID - 1 );
					if ( grassGrid[ gz * GGRID + gx ] < 6u ) {
						int px	    = std::clamp( int( ( sx + 0.85f ) / 1.70f * PGRID ), 0, PGRID - 1 ),
						    pz	    = std::clamp( int( ( sz + 0.85f ) / 1.70f * PGRID ), 0, PGRID - 1 );
						bool onRock = false;
						float sy    = -10.0f;
						for ( const auto& g : soilCells[ pz * PGRID + px ] ) {
							if ( g.isRock && glm::distance( glm::vec2( sx, sz ), glm::vec2( g.pos.x, g.pos.z ) ) <
									     g.radius + 0.012f ) {
								onRock = true;
								break;
							}
							if ( !g.isRock && g.pos.y <= 0.16f && g.pos.y > sy ) sy = g.pos.y;
						}
						if ( !onRock && sy > -0.35f ) {
							float sh = sampleCanopyShade( glm::vec3( sx, sy, sz ) );
							if ( sh > 0.34f ) {
								grassGrid[ gz * GGRID + gx ]++;
								grassBlades.push_back(
								    { glm::vec3( sx, sy + 0.0075f, sz ), 0.004f, rand01() * 6.28f, sh, gb.gen + 1 } );
							}
						}
					}
				}
			}
		}

		// Update flying seeds and collide them directly with settled soil/rock particles!
		for ( auto& s : seeds ) {
			if ( !s.active ) continue;
			s.dir		  = glm::normalize( s.dir + glm::vec3( 0.0f, -1.35f * dt, 0.0f ) );
			glm::vec3 nextPos = s.pos + s.dir * s.speed * dt;
			glm::vec3 hitP( 0.0f );
			bool isRock  = false;
			float segLen = glm::distance( s.pos, nextPos );
			// Check particle sphere hit along step
			bool hitParticle = false;
			int cx		 = std::clamp( int( ( nextPos.x + 0.85f ) / 1.70f * float( PGRID ) ), 0, PGRID - 1 );
			int cz		 = std::clamp( int( ( nextPos.z + 0.85f ) / 1.70f * float( PGRID ) ), 0, PGRID - 1 );
			for ( int dz = -1; dz <= 1 && !hitParticle; ++dz ) {
				int nz = cz + dz;
				if ( nz < 0 || nz >= PGRID ) continue;
				for ( int dx = -1; dx <= 1 && !hitParticle; ++dx ) {
					int nx = cx + dx;
					if ( nx < 0 || nx >= PGRID ) continue;
					for ( const auto& g : soilCells[ nz * PGRID + nx ] ) {
						if ( glm::distance( nextPos, g.pos ) <= g.radius * 1.05f ) {
							hitParticle = true;
							hitP	    = g.pos + glm::vec3( 0.0f, g.radius * 0.6f, 0.0f );
							isRock	    = g.isRock;
							break;
						}
					}
				}
			}
			if ( hitParticle ) {
				if ( !isRock )
					plantSeedAt( hitP, s.dir, s.genes, s.seed );
				else
					activeSoilPushes.push_back(
					    { hitP + glm::vec3( 0, 0.02f, 0 ), hitP - glm::vec3( 0, 0.02f, 0 ), 0.04f, 180.0f } );
				s.active = false;
			} else {
				float groundY = sampleSoilHeight( nextPos.x, nextPos.z );
				if ( nextPos.y <= groundY && terrainReady ) {
					plantSeedAt( glm::vec3( nextPos.x, groundY, nextPos.z ), s.dir, s.genes, s.seed );
					s.active = false;
				} else if ( std::abs( nextPos.x ) > 0.85f || std::abs( nextPos.z ) > 0.85f || nextPos.y < -0.37f ) {
					s.active = false;
				} else {
					s.pos = nextPos;
				}
			}
		}
		seeds.erase( std::remove_if( seeds.begin(), seeds.end(), []( const seedProjectile_t& s ) { return !s.active; } ), seeds.end() );

		// Emit anti-erosion root binding pockets (strength < 0) around active roots so soil binds to roots on slopes/floods!
		for ( size_t i = 0; i < nodePool.size(); i += 3 ) {
			const auto& n = nodePool[ i ];
			if ( !n.active || n.broken || !n.isRoot || n.parent < 0 ) continue;
			const auto& pn = nodePool[ n.parent ];
			if ( !pn.active ) continue;
			activeSoilPushes.push_back( { pn.pos, n.pos, 0.028f, -1.0f } );
		}

		glm::vec3 fwd( std::sin( camYaw ), 0.0f, -std::cos( camYaw ) );
		glm::vec3 right( std::cos( camYaw ), 0.0f, std::sin( camYaw ) );
		glm::vec3 force( 0.0f );
		if ( upKey ) force += fwd;
		if ( downKey ) force -= fwd;
		if ( leftKey ) force -= right;
		if ( rightKey ) force += right;
		if ( glm::length( force ) > 0.001f ) force = glm::normalize( force ) * 7.8f;

		float tempF   = seasonTempFactor();
		bool isAutumn = ( yearProgress >= 0.50f && yearProgress < 0.75f );
		bool isWinter = ( yearProgress >= 0.75f );

		for ( size_t i = 0; i < plants.size(); ++i ) {
			auto& pl = plants[ i ];
			if ( !pl.active || pl.dead ) continue;
			pl.age += dt;
			float wSoil = sampleWater( pl.collarPos - glm::vec3( 0.0f, 0.035f, 0.0f ) );
			float nSoil = sampleNutrients( pl.collarPos - glm::vec3( 0.0f, 0.035f, 0.0f ) );
			float wDraw = std::min( 0.042f * dt, std::max( 0.0f, wSoil - 0.14f ) * 0.30f * dt );
			if ( wDraw > 0.0f ) {
				pl.waterPool = std::min( 1.0f, pl.waterPool + wDraw * 5.2f );
				consumeWater( pl.collarPos - glm::vec3( 0.0f, 0.035f, 0.0f ), wDraw );
			}
			pl.nutrientPool = glm::mix( pl.nutrientPool, nSoil, 0.5f * dt );
			float leafActivity =
			    ( pl.genes.species == 1 || pl.genes.species >= 2 ) ? 0.85f : ( isWinter ? 0.08f : ( isAutumn ? 0.45f : 1.0f ) );
			float lightF   = ( pl.genes.species >= 2 ) ? sampleCanopyShade( pl.collarPos ) : 1.0f;
			float photo    = sunIntensity * lightF * std::min( 1.0f, pl.waterPool * 1.4f ) * leafActivity * tempF;
			pl.glucosePool = std::clamp( pl.glucosePool + ( photo * 0.085f + 0.015f ) * dt, 0.25f, 1.0f );
			pl.waterPool   = std::clamp( pl.waterPool - ( 0.007f + photo * 0.014f ) * dt, 0.0f, 1.0f );
			pl.growTimer += dt * ( 0.35f + 0.65f * tempF ) * ( isWinter ? 0.18f : 1.0f );
			float growInterval = ( pl.genes.species >= 2 ) ? 0.14f : 0.22f;
			if ( pl.growTimer >= growInterval ) {
				pl.growTimer = 0.0f;
				growPlantStep( int( i ) );
				if ( pl.genes.species == 4 && pl.nodeCount >= 3 && lightF > 0.30f && rand01() < 0.85f ) {
					float a	   = rand01() * 6.283185f;
					float dist = 0.032f + rand01() * 0.055f;
					glm::vec3 sp( std::clamp( pl.collarPos.x + std::cos( a ) * dist, -0.78f, 0.78f ), 0.0f,
						      std::clamp( pl.collarPos.z + std::sin( a ) * dist, -0.78f, 0.78f ) );
					sp.y	     = sampleSoilHeight( sp.x, sp.z );
					bool blocked = false;
					for ( const auto& rk : rocks )
						if ( glm::distance( glm::vec2( sp.x, sp.z ), glm::vec2( rk.pos.x, rk.pos.z ) ) <
						     rk.radius + 0.025f ) {
							blocked = true;
							break;
						}
					for ( const auto& op : plants )
						if ( op.active && !op.dead &&
						     glm::distance( glm::vec2( sp.x, sp.z ), glm::vec2( op.collarPos.x, op.collarPos.z ) ) <
							 0.020f ) {
							blocked = true;
							break;
						}
					if ( !blocked && sampleCanopyShade( sp ) > 0.28f ) plantSeedAt( sp, glm::vec3( 0, -1, 0 ), pl.genes, rng() );
				}
			}
		}

		// Cosserat Rod Simulation (Position + Embedded Quaternion Orientation + Darboux Bending/Twisting)
		float breezeT = float( plants.size() ) * 0.37f + yearProgress * 62.8318f + timeOfDay * 188.495f;
		for ( size_t i = 0; i < nodePool.size(); ++i ) {
			auto& n = nodePool[ i ];
			if ( !n.active ) continue;
			if ( n.broken ) {
				n.breakAge += dt;
				n.vel.y -= 1.8f * dt;
				n.vel *= std::pow( 0.88f, dt * 60.0f );
				glm::vec3 d = n.vel * dt;
				n.pos += d;
				n.prevPos += d;
				float gy = sampleSoilHeight( n.pos.x, n.pos.z );
				if ( n.pos.y < gy ) {
					n.pos.y = gy;
					n.vel *= 0.35f;
				}
				if ( n.breakAge > 5.0f ) {

					freeNode( int( i ) );
				}
				continue;
			}
			if ( n.parent < 0 ) {
				n.pos = n.prevPos = n.restPos;
				continue;
			}
			glm::vec3 v  = ( n.pos - n.prevPos ) * std::pow( 0.84f, dt * 60.0f );
			n.prevPos    = n.pos;
			bool isGrass = ( plants[ n.plantId ].genes.species >= 2 );
			glm::vec3 wind( std::sin( breezeT * 1.4f + n.pos.x * 7.0f + n.pos.z * 5.0f ) * ( isGrass ? 0.18f : 0.07f ), 0.0f,
					std::cos( breezeT * 1.1f + n.pos.z * 6.0f ) * ( isGrass ? 0.14f : 0.05f ) );
			glm::vec3 ext = n.isRoot ? glm::vec3( 0.0f ) : ( force + wind );
			float stiff   = n.bendStiff * ( n.isRoot ? 0.65f : 0.42f );
			n.pos += v + ( ( n.restPos - n.pos ) * ( stiff * 34.0f ) + ext ) * ( dt * dt );
			if ( n.isRoot )
				n.pos.y = std::min( n.pos.y, plants[ n.plantId ].collarPos.y - 0.002f );
			else
				n.pos.y = std::max( n.pos.y, plants[ n.plantId ].collarPos.y + 0.002f );
		}

		// Distance + Cosserat Director Frame + Darboux Bending/Twist Constraints
		for ( int it = 0; it < 0; ++it ) {
			for ( size_t i = 0; i < nodePool.size(); ++i ) {
				auto& n = nodePool[ i ];
				if ( !n.active || n.broken || n.parent < 0 ) continue;
				auto& p = nodePool[ n.parent ];
				if ( !p.active ) continue;
				glm::vec3 diff = n.pos - p.pos;
				float dist     = glm::length( diff );
				if ( dist < 1e-5f ) continue;
				float corr = ( dist - n.restLen ) / dist;
				float wP = ( p.parent < 0 ) ? 0.0f : 0.25f, wC = 0.75f;
				p.pos += diff * ( corr * wP );
				n.pos -= diff * ( corr * wC );

				glm::vec3 curDir   = glm::normalize( n.pos - p.pos );
				glm::quat targetQ  = alignQuat( n.dir, curDir ) * n.q;
				glm::quat restRelQ = p.q * glm::quat( 1.0f, n.restDarboux.x * 0.5f * n.restLen, n.restDarboux.y * 0.5f * n.restLen,
								      n.restDarboux.z * 0.5f * n.restLen );
				restRelQ	   = glm::normalize( restRelQ );
				n.q		   = glm::normalize( glm::slerp( targetQ, restRelQ, n.bendStiff * 0.24f ) );
				n.dir		   = curDir;
				glm::mat3 m	   = glm::mat3_cast( n.q );
				n.uAxis		   = m[ 0 ];
				n.vAxis		   = m[ 2 ];

				if ( it == 4 && !n.isRoot ) {
					glm::vec3 curDarboux = darbouxVector( p.q, n.q, n.restLen );
					float strain	     = glm::length( curDarboux - n.restDarboux ) * n.restLen;
					if ( strain > n.maxStrain && !n.isLeader && n.depth > 2 ) {
						n.broken = true;
						auto& ch = p.children;
						ch.erase( std::remove( ch.begin(), ch.end(), int( i ) ), ch.end() );
						n.parent = -1;
						n.vel	 = glm::vec3( ( rand01() - 0.5f ) * 0.25f, 0.05f, ( rand01() - 0.5f ) * 0.25f );
					}
				}
			}
		}

		// Build GPU Render Buffers (Multi-strand braided trunks/branches, single/wheat grass blades, and foliage)
		gpuCapsules.clear();
		gpuLeafVerts.clear();
		gpuOverlayLines.clear();
		float windPhase = yearProgress * 62.8318f + timeOfDay * 188.495f;
		glm::vec3 tint( 1.0f );
		if ( isAutumn )
			tint = glm::vec3( 1.32f, 0.76f, 0.30f );
		else if ( isWinter )
			tint = glm::vec3( 0.85f, 0.88f, 0.94f );
		for ( size_t i = 0; i < 0; ++i ) {
			const auto& n = nodePool[ i ];
			if ( !n.active || n.parent < 0 || !nodePool[ n.parent ].active ) continue;
			const auto& p  = nodePool[ n.parent ];
			const auto& pl = plants[ n.plantId ];
			float segDist  = glm::distance( p.pos, n.pos );
			if ( segDist < 1e-5f || segDist > std::max( 0.08f, n.restLen * 2.2f ) ) continue;
			float wetShade = n.isRoot ? ( 1.0f - 0.35f * sampleWater( n.pos ) ) : 1.0f;
			// Li et al. 2024: Multi-strand bundled geometry for thick tree trunks & boughs!
			if ( pl.genes.species < 2 && n.strandCount >= 2 ) {
				int strands   = std::min( 7, 2 + n.strandCount / 4 );
				float bundleR = p.radius * 0.72f;
				float strandR = std::max( 0.00035f, p.radius * 0.34f );
				for ( int s = 0; s < strands; ++s ) {
					float rf       = std::sqrt( ( float( s ) + 0.5f ) / float( strands ) );
					float a0       = float( s ) * 2.399963f + p.twistAngle * 0.65f;
					float a1       = float( s ) * 2.399963f + n.twistAngle * 0.65f;
					glm::vec3 off0 = ( p.uAxis * std::cos( a0 ) + p.vAxis * std::sin( a0 ) ) * ( bundleR * rf );
					glm::vec3 off1 = ( n.uAxis * std::cos( a1 ) + n.vAxis * std::sin( a1 ) ) * ( n.radius * 0.72f * rf );
					glm::vec3 cA   = p.color * ( 0.88f + 0.18f * std::sin( a0 ) );
					glm::vec3 cB   = n.color * ( 0.88f + 0.18f * std::sin( a1 ) );
					gpuCapsules.push_back(
					    { glm::vec4( p.pos + off0, strandR ),
					      glm::vec4( n.pos + off1, ( n.isTip ? 0.00012f : std::max( 0.00022f, n.radius * 0.34f ) ) ),
					      glm::vec4( cA, 1.0f ), glm::vec4( cB, 1.0f ) } );
				}
			} else {
				float rTip  = n.isTip ? 0.00012f : std::max( 0.00022f, n.radius * 0.65f );
				float rBase = std::max( rTip, p.radius * 0.75f );
				gpuCapsules.push_back( { glm::vec4( p.pos, rBase ), glm::vec4( n.pos, rTip ), glm::vec4( p.color * wetShade, 1.0f ),
							 glm::vec4( n.color * wetShade, 1.0f ) } );
			}
			if ( n.isRoot || n.broken ) continue;
			if ( pl.genes.species >= 2 ) {
				// Grass blade ribbon along every shoot segment + golden wheat grain spikelets at tips of species 3!
				glm::vec3 seg = n.pos - p.pos;
				float sLen    = glm::length( seg );
				if ( sLen > 1e-4f ) {
					glm::vec3 up   = seg / sLen;
					glm::vec3 side = n.uAxis;
					float w0       = ( pl.genes.species == 3 ? 0.0042f : 0.0024f ) * pl.genes.leafScale *
						   std::max( 0.25f, 1.0f - float( n.depth ) * 0.13f );
					float w1       = w0 * 0.72f;
					glm::vec3 col  = glm::clamp( n.color * tint, glm::vec3( 0.05f ), glm::vec3( 1.0f ) );
					glm::vec3 norm = glm::normalize( glm::cross( side, up ) + glm::vec3( 0.0f, 0.2f, 0.0f ) );
					glm::vec3 v0 = p.pos - side * w0, v1 = p.pos + side * w0;
					glm::vec3 v2 = n.pos + side * w1, v3 = n.pos - side * w1;
					gpuLeafVerts.push_back( { glm::vec4( v0, 0.0f ), glm::vec4( norm, 0.0f ), glm::vec4( col, 1.0f ) } );
					gpuLeafVerts.push_back( { glm::vec4( v1, 1.0f ), glm::vec4( norm, 0.0f ), glm::vec4( col, 1.0f ) } );
					gpuLeafVerts.push_back( { glm::vec4( v2, 1.0f ), glm::vec4( norm, 1.0f ), glm::vec4( col, 1.0f ) } );
					gpuLeafVerts.push_back( { glm::vec4( v0, 0.0f ), glm::vec4( norm, 0.0f ), glm::vec4( col, 1.0f ) } );
					gpuLeafVerts.push_back( { glm::vec4( v2, 1.0f ), glm::vec4( norm, 1.0f ), glm::vec4( col, 1.0f ) } );
					gpuLeafVerts.push_back( { glm::vec4( v3, 0.0f ), glm::vec4( norm, 1.0f ), glm::vec4( col, 1.0f ) } );
				}
				// Golden Wheat Seed Head at the tip of multi-bladed wheat grass (species == 3)!
				if ( pl.genes.species == 3 && n.isTip && n.depth >= 3 ) {
					glm::vec3 gCol( 0.94f, 0.78f, 0.26f );
					for ( int k = 0; k < 5; ++k ) {
						float t	       = float( k ) * 0.22f;
						float sideSgn  = ( k % 2 == 0 ) ? 1.0f : -1.0f;
						glm::vec3 base = n.pos + n.dir * ( t * 0.022f ) + n.uAxis * ( sideSgn * 0.0022f );
						glm::vec3 tip  = base + n.dir * 0.009f + n.uAxis * ( sideSgn * 0.0045f );
						gpuCapsules.push_back( { glm::vec4( base, 0.0023f ), glm::vec4( tip, 0.0008f ),
									 glm::vec4( gCol, 1.0f ), glm::vec4( 1.0f, 0.88f, 0.36f, 1.0f ) } );
					}
				}
				continue;
			}
			// Tree foliage (broadleaf & conifer)
			if ( n.depth < 2 ) continue;
			if ( pl.genes.species == 0 && isWinter ) continue;
			int leafCount = ( pl.genes.species == 1 ) ? 4 : ( n.isTip ? 3 : 1 );
			float lScale =
			    ( pl.genes.species == 1 ? 0.0055f : 0.0075f ) * pl.genes.leafScale * ( isAutumn && pl.genes.species == 0 ? 0.82f : 1.0f );
			glm::vec3 baseLeaf = ( pl.genes.species == 1 ) ? glm::vec3( 0.14f, 0.36f + pl.genes.hueShift * 0.25f, 0.16f )
								       : glm::vec3( 0.22f + pl.genes.hueShift * 0.35f, 0.56f, 0.18f );
			glm::vec3 lCol	   = glm::clamp( baseLeaf * ( pl.genes.species == 1 ? glm::vec3( 0.96f, 0.98f, 1.02f ) : tint ),
							 glm::vec3( 0.05f ), glm::vec3( 1.0f ) );
			for ( int k = 0; k < leafCount; ++k ) {
				float ang	  = float( k ) * ( 6.283185f / float( leafCount ) ) + float( n.depth ) * 0.9f;
				glm::vec3 radial  = glm::normalize( n.uAxis * std::cos( ang ) + n.vAxis * std::sin( ang ) +
								    n.dir * ( pl.genes.species == 1 ? 0.25f : 0.55f ) );
				glm::vec3 side	  = glm::normalize( glm::cross( radial, n.dir ) + n.vAxis * 0.15f );
				glm::vec3 flutter = side * ( std::sin( windPhase + n.pos.x * 16.0f + float( k ) ) * 0.0022f );
				glm::vec3 c	  = n.pos + radial * ( lScale * 0.55f ) + flutter;
				glm::vec3 up	  = radial * ( lScale * ( pl.genes.species == 1 ? 0.72f : 0.52f ) );
				glm::vec3 rt	  = side * ( lScale * ( pl.genes.species == 1 ? 0.18f : 0.36f ) );
				glm::vec3 norm	  = glm::normalize( glm::cross( rt, up ) );
				float kind	  = ( pl.genes.species == 1 ) ? 1.0f : 0.0f;
				glm::vec3 v0 = c - rt - up, v1 = c + rt - up, v2 = c + rt + up, v3 = c - rt + up;
				gpuLeafVerts.push_back( { glm::vec4( v0, 0.0f ), glm::vec4( norm, 0.0f ), glm::vec4( lCol, kind ) } );
				gpuLeafVerts.push_back( { glm::vec4( v1, 1.0f ), glm::vec4( norm, 0.0f ), glm::vec4( lCol, kind ) } );
				gpuLeafVerts.push_back( { glm::vec4( v2, 1.0f ), glm::vec4( norm, 1.0f ), glm::vec4( lCol, kind ) } );
				gpuLeafVerts.push_back( { glm::vec4( v0, 0.0f ), glm::vec4( norm, 0.0f ), glm::vec4( lCol, kind ) } );
				gpuLeafVerts.push_back( { glm::vec4( v2, 1.0f ), glm::vec4( norm, 1.0f ), glm::vec4( lCol, kind ) } );
				gpuLeafVerts.push_back( { glm::vec4( v3, 0.0f ), glm::vec4( norm, 1.0f ), glm::vec4( lCol, kind ) } );
			}
		}
		for ( const auto& s : seeds ) {
			if ( !s.active ) continue;
			glm::vec3 sc = ( s.genes.species >= 2 ) ? glm::vec3( 0.55f, 0.95f, 0.32f ) : glm::vec3( 0.96f, 0.78f, 0.28f );
			gpuCapsules.push_back( { glm::vec4( s.pos - s.dir * 0.014f, 0.005f ), glm::vec4( s.pos + s.dir * 0.014f, 0.007f ),
						 glm::vec4( sc, 1.0f ), glm::vec4( 0.85f, 0.95f, 0.45f, 1.0f ) } );
		}
		glm::vec3 dialCtr( 0.72f, 0.32f, -0.72f );
		glm::vec3 sOff = glm::normalize( glm::vec3( sunDir.x, std::max( 0.15f, sunDir.y ), sunDir.z ) ) * 0.075f;
		gpuCapsules.push_back( { glm::vec4( dialCtr, 0.002f ), glm::vec4( dialCtr + sOff, 0.001f ), glm::vec4( 1.0f, 0.88f, 0.35f, 2.0f ),
					 glm::vec4( 1.0f, 0.95f, 0.65f, 1.0f ) } );
		gpuCapsules.push_back( { glm::vec4( dialCtr + sOff, 0.009f ), glm::vec4( dialCtr + sOff, 0.009f ),
					 glm::vec4( 1.0f, 0.85f, 0.22f, 2.0f ), glm::vec4( 1.0f, 0.96f, 0.55f, 1.0f ) } );
		gpuCapsules.push_back( { glm::vec4( dialCtr, 0.004f ), glm::vec4( dialCtr - glm::vec3( sOff.x, 0.0f, sOff.z ) * 0.85f, 0.0015f ),
					 glm::vec4( 0.35f, 0.32f, 0.45f, 2.0f ), glm::vec4( 0.55f, 0.50f, 0.68f, 1.0f ) } );
		for ( const auto& d : rainDrops ) {
			if ( !d.active ) continue;
			glm::vec3 dir = glm::normalize( d.vel );
			gpuCapsules.push_back( { glm::vec4( d.pos - dir * 0.015f, 0.0012f ), glm::vec4( d.pos + dir * 0.015f, 0.0012f ),
						 glm::vec4( 0.35f, 0.72f, 1.00f, 1.0f ), glm::vec4( 0.75f, 0.92f, 1.00f, 1.0f ) } );
		}
		for ( const auto& gb : grassBlades ) {
			float ca = std::cos( gb.phase ), sa = std::sin( gb.phase );
			glm::vec3 rt( ca * 0.0016f, 0.0f, sa * 0.0016f );
			glm::vec3 tip = gb.pos + glm::vec3( -sa * gb.h * 0.28f, gb.h, ca * gb.h * 0.28f );
			glm::vec3 c0 = glm::vec3( 0.14f, 0.44f, 0.10f ) * gb.shade, c1 = glm::vec3( 0.34f, 0.76f, 0.18f ) * gb.shade;
			glm::vec3 nrm( -sa, 0.35f, ca );
			gpuLeafVerts.push_back( { glm::vec4( gb.pos - rt, 0.0f ), glm::vec4( nrm, 0.0f ), glm::vec4( c0, 1.0f ) } );
			gpuLeafVerts.push_back( { glm::vec4( gb.pos + rt, 1.0f ), glm::vec4( nrm, 0.0f ), glm::vec4( c0, 1.0f ) } );
			gpuLeafVerts.push_back( { glm::vec4( tip, 0.5f ), glm::vec4( nrm, 1.0f ), glm::vec4( c1, 1.0f ) } );
		}

		// Slice Cross-Section Rings + Xylem (cyan-blue upward water) & Phloem (gold-orange downward sugar)
		float pulse = std::fmod( timeOfDay * 90.0f, 1.0f );
		for ( size_t i = 0; i < nodePool.size(); ++i ) {
			const auto& n = nodePool[ i ];
			if ( !n.active || n.broken || n.parent < 0 || !nodePool[ n.parent ].active ) continue;
			const auto& p	= nodePool[ n.parent ];
			float radialOff = std::max( p.radius, n.radius ) + 0.0028f;

			// Xylem vessel (+uAxis side, cyan-blue, upward water transport from roots to canopy)
			glm::vec3 xA = p.pos + p.uAxis * radialOff;
			glm::vec3 xB = n.pos + n.uAxis * radialOff;
			float xBeat  = 0.72f + 0.28f * std::sin( ( float( n.depth ) * 0.65f - pulse * 6.283185f ) );
			glm::vec4 xCol( 0.12f * xBeat, 0.78f * xBeat, 1.00f, 1.0f );
			gpuOverlayLines.push_back( { glm::vec4( xA, 1.0f ), xCol } );
			gpuOverlayLines.push_back( { glm::vec4( xB, 1.0f ), xCol } );

			// Phloem sieve tube (-uAxis side, warm gold-orange, downward sugar transport from leaves to roots)
			glm::vec3 pA = p.pos - p.uAxis * radialOff;
			glm::vec3 pB = n.pos - n.uAxis * radialOff;
			float pBeat  = 0.72f + 0.28f * std::sin( ( float( n.depth ) * 0.65f + pulse * 6.283185f ) );
			glm::vec4 pCol( 1.00f, 0.66f * pBeat, 0.12f * pBeat, 1.0f );
			gpuOverlayLines.push_back( { glm::vec4( pA, 1.0f ), pCol } );
			gpuOverlayLines.push_back( { glm::vec4( pB, 1.0f ), pCol } );

			// Cross-sectional slice ring (12-segment polygon perpendicular to Cosserat director frame)
			float sliceR	  = std::max( 0.0032f, n.radius * 1.28f );
			glm::vec4 ringCol = n.isRoot ? glm::vec4( 0.30f, 0.85f, 0.98f, 0.85f ) : glm::vec4( 0.55f, 0.98f, 0.65f, 0.85f );
			for ( int s = 0; s < 12; ++s ) {
				float a0     = float( s ) * ( 6.2831853f / 12.0f );
				float a1     = float( s + 1 ) * ( 6.2831853f / 12.0f );
				glm::vec3 r0 = n.pos + ( n.uAxis * std::cos( a0 ) + n.vAxis * std::sin( a0 ) ) * sliceR;
				glm::vec3 r1 = n.pos + ( n.uAxis * std::cos( a1 ) + n.vAxis * std::sin( a1 ) ) * sliceR;
				gpuOverlayLines.push_back( { glm::vec4( r0, 1.0f ), ringCol } );
				gpuOverlayLines.push_back( { glm::vec4( r1, 1.0f ), ringCol } );
			}
		}
	}
	void stepPhysics( float dt, bool hasRay, glm::vec3 rayOrigin, glm::vec3 rayDir, bool strongClick ) {
		if ( hasRay ) {
			glm::vec3 hitP( 0.0f );
			bool isRock = false;
			if ( hitSoilParticleRay( rayOrigin, rayDir, hitP, isRock ) ) {
				activeSoilPushes.push_back( { hitP + glm::vec3( 0.0f, 0.03f, 0.0f ), hitP - glm::vec3( 0.0f, 0.03f, 0.0f ), 0.065f,
							      strongClick ? 420.0f : 180.0f } );
			}
		}
		update( dt, rayOrigin, 0.0f, 0.0f, false, false, false, false );
	}
};
