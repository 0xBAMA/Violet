// =============================================================================
// trees.h - 14-Stage 3D L-System Trees, Pipe-Model Tapering, Crown AO & Ruins
// =============================================================================
#ifndef TREES_H
#define TREES_H

#include "worldGen.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <string>
#include <vector>

struct treeNode_t {
	glm::vec3 pos;
	glm::vec3 restPos;
	float windWeight;
};

struct treeRod_t {
	uint32_t a, b;
	int parentRod;
	float restLen;
	glm::vec3 color;
	bool isRoot;
	bool isLeaf;
	float downstreamWeight;
};

struct treeInstance_t {
	glm::vec3 basePos;
	uint32_t seed;
	uint8_t species; // 0 = oak, 1 = conifer, 2 = willow, 3 = birch
	bool isBush;
	int growthStage;
	float vigor;
	float geneticVigor;
	float waterReserve;
	float energy;
	float seedTimer;
	float pollination;
	std::string lsysString;
	std::vector< treeNode_t > nodes;
	std::vector< treeRod_t > rods;
};

struct grassClump_t {
	glm::vec3 pos, normal;
	float shelter, lushness, fertility, density, baseHeight;
	bool hasFlower;
	glm::vec3 flowerColor;
};

struct fallingLitter_t {
	glm::vec3 pos, vel, color;
	float len, life, spin, fertilityBoost;
	bool isLeaf, settled;
};

struct canopyFruit_t {
	glm::vec3 pos;
	uint8_t species;
	float ripeness;
	bool eaten;
};

struct forestSystem_t {
	std::vector< treeInstance_t > trees;
	std::vector< grassClump_t > clumps;
	std::vector< canopyFruit_t > fruits;
	std::vector< fallingLitter_t > litter;

	static void expandLSystemStage( treeInstance_t& tr ) {
		const char* forkRules[] = { "F[/+FB][\\-FA]", "F[+FA]F[^FB]", "FF[/^FB][\\&FA]", "FF[+FA][\\-FB]L", "F[+FB]FF[-FA]", "F[/+F[+L]B]F" };
		const char* leaderRules[] = { "FF[+L]/+FA", "FF[-L]\\-FB", "FF[^L]^FA", "FF[&L]&FB", "FF/+LA", "FF\\-LB", "F[+L]+^FA", "F[-L]-&FB" };
		std::mt19937 rng( tr.seed ^ ( uint32_t( tr.growthStage ) * 2654435761u ) );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );

		if ( tr.lsysString.empty() ) {
			tr.lsysString = tr.isBush ? "FA" : "FFFA";
			return;
		}
		size_t maxLen = tr.isBush ? 2600u : 9600u;
		if ( tr.lsysString.size() >= maxLen ) return;

		std::string next;
		next.reserve( tr.lsysString.size() + 192 );
		for ( size_t i = 0; i < tr.lsysString.size(); ++i ) {
			char c = tr.lsysString[ i ];
			if ( ( c == 'A' || c == 'B' ) && next.size() < maxLen ) {
				float r = u01( rng );
				// 38% chance bud stays dormant this stage -> organic asymmetrical growth & less work
				if ( r < 0.38f ) {
					next += c;
				} else if ( r < 0.62f ) {
					next += forkRules[ rng() % 6 ];
				} else if ( r < 0.88f ) {
					next += leaderRules[ rng() % 8 ];
				} else {
					next += "F[+L][-L][^L][&L]";
				}
			} else if ( c == 'F' && next.size() + 10 < maxLen && u01( rng ) < 0.06f ) {
				next += ( u01( rng ) < 0.5f ) ? "F[/+FA]" : "F[\\-FB]";
			} else {
				next += c;
			}
		}
		tr.lsysString = std::move( next );
	}
	void rebuildTreeSkeleton( treeInstance_t& tr, const worldMaps_t& world ) const {
		tr.nodes.clear();
		tr.rods.clear();
		std::mt19937 rng( tr.seed );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );

		float barkShift	  = 0.78f + 0.42f * u01( rng );
		glm::vec3 barkCol = tr.isBush		   ? glm::vec3( 0.25f, 0.19f, 0.10f ) * barkShift
				    : ( tr.species == 1u ) ? glm::vec3( 0.27f, 0.17f, 0.11f ) * barkShift
				    : ( tr.species == 2u ) ? glm::vec3( 0.24f, 0.23f, 0.14f ) * barkShift
							   : glm::vec3( 0.30f + 0.05f * u01( rng ), 0.18f + 0.04f * u01( rng ), 0.09f ) * barkShift;
		glm::vec3 rootCol = glm::vec3( 0.38f, 0.24f, 0.11f ) * barkShift;
		glm::vec3 leafCol = tr.isBush ? glm::vec3( 0.18f + 0.12f * u01( rng ), 0.50f + 0.22f * u01( rng ), 0.10f + 0.06f * u01( rng ) )
				    : ( tr.species == 1u ) ? glm::vec3( 0.12f, 0.42f + 0.18f * u01( rng ), 0.15f )
				    : ( tr.species == 2u )
					? glm::vec3( 0.16f, 0.46f + 0.18f * u01( rng ), 0.12f )
					: glm::vec3( 0.16f + 0.14f * u01( rng ), 0.48f + 0.24f * u01( rng ), 0.09f + 0.08f * u01( rng ) );

		glm::vec3 rootWorld = tr.basePos;
		tr.nodes.push_back( { rootWorld, rootWorld, 0.0f } );

		float yaw0 = u01( rng ) * 6.28318f;
		glm::mat3 initBasis( glm::vec3( std::cos( yaw0 ), 0.0f, -std::sin( yaw0 ) ), glm::vec3( 0.0f, 1.0f, 0.0f ),
				     glm::vec3( std::sin( yaw0 ), 0.0f, std::cos( yaw0 ) ) );
		auto rotLocal = []( glm::mat3& b, glm::vec3 axis, float a ) { b = b * glm::mat3( glm::rotate( glm::mat4( 1.0f ), a, axis ) ); };

		uint32_t gx0 =
		    uint32_t( std::clamp( int( ( tr.basePos.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 6, int( worldMaps_t::DIM_XZ ) - 7 ) );
		uint32_t gz0 =
		    uint32_t( std::clamp( int( ( tr.basePos.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 6, int( worldMaps_t::DIM_XZ ) - 7 ) );
		float localMoist = float( world.soilMoist[ world.idx( gx0, gz0 ) ] ) / 255.0f;
		float localFert	 = world.soilFertility[ world.idx( gx0, gz0 ) ];
		float hL	 = world.exactSurfY[ world.idx( gx0 - 6u, gz0 ) ];
		float hR	 = world.exactSurfY[ world.idx( gx0 + 6u, gz0 ) ];
		float hD	 = world.exactSurfY[ world.idx( gx0, gz0 - 6u ) ];
		float hU	 = world.exactSurfY[ world.idx( gx0, gz0 + 6u ) ];
		glm::vec3 slopeLean( ( hL - hR ) * 0.045f, 0.0f, ( hD - hU ) * 0.045f );
		float exposure = std::clamp( ( world.exactSurfY[ world.idx( gx0, gz0 ) ] - 16.5f ) / 24.0f, 0.0f, 1.0f );
		glm::vec3 prevWind( 0.04f + 0.05f * exposure, 0.0f, 0.02f + 0.04f * exposure );
		glm::vec3 envBias = slopeLean * 0.55f + prevWind * ( 0.85f - 0.45f * localMoist );

		leafCol = glm::mix( leafCol * glm::vec3( 1.18f, 0.94f, 0.72f ), leafCol * glm::vec3( 0.90f, 1.12f, 0.95f ), localMoist );

		float vigorScale  = 0.76f + 0.34f * tr.geneticVigor;
		float sizeScale	  = ( 0.78f + 0.52f * u01( rng ) ) * ( 0.74f + 0.28f * localMoist + 0.22f * localFert ) * vigorScale;
		float scaleFactor = ( tr.isBush ? 0.0022f : 0.0052f ) * sizeScale * ( 0.48f + 0.056f * float( tr.growthStage ) );
		float baseAng	  = glm::radians( ( tr.isBush ? 42.0f : ( tr.species == 1u ? 46.0f : 44.0f ) ) * ( 0.88f + 0.24f * localMoist ) );

		struct turtleFrame_t {
			uint32_t nodeIdx;
			int parentRod;
			glm::mat3 basis;
			float stepLen;
			float wind;
		};
		std::vector< turtleFrame_t > stack;
		turtleFrame_t cur{ 0u, -1, initBasis, scaleFactor, 0.0f };
		glm::vec3 sunDir = glm::normalize( glm::vec3( 0.45f, 0.85f, 0.35f ) );

		for ( char cmd : tr.lsysString ) {
			float jAng = baseAng * ( 0.45f + 1.15f * u01( rng ) );
			if ( cmd == 'F' || cmd == 'A' || cmd == 'B' ) {
				rotLocal( cur.basis, glm::vec3( u01( rng ) - 0.5f, ( u01( rng ) - 0.5f ) * 0.8f, u01( rng ) - 0.5f ), 0.26f );
				float photoBias = ( tr.species == 2u && cur.wind > 0.45f ) ? -0.12f : ( tr.isBush ? 0.03f : 0.05f );
				glm::vec3 steer = glm::mix( glm::column( cur.basis, 1 ), sunDir, photoBias ) + envBias * ( 0.22f + 0.35f * cur.wind );
				glm::vec3 growDir = glm::normalize( steer );
				glm::vec3 rightOr = glm::normalize( glm::cross( growDir, glm::column( cur.basis, 2 ) ) );
				glm::vec3 fwdOr	  = glm::cross( rightOr, growDir );
				cur.basis	  = glm::mat3( rightOr, growDir, fwdOr );

				glm::vec3 pA	    = tr.nodes[ cur.nodeIdx ].restPos;
				float sunAlign	    = std::max( 0.25f, glm::dot( growDir, sunDir ) );
				float internodePush = 1.0f + 0.048f * float( tr.growthStage ) * ( 1.0f - cur.wind * 0.65f );
				float segLen	    = cur.stepLen * internodePush * ( 0.62f + 0.72f * u01( rng ) );
				glm::vec3 pB	    = pA + growDir * segLen;

				if ( world.isInsideRock( pB, 0.0015f ) ) {
					glm::vec3 pushDir =
					    glm::normalize( glm::cross( growDir, glm::vec3( 0.0f, 1.0f, 0.0f ) ) + glm::vec3( 0.05f, 0.45f, 0.05f ) );
					growDir = glm::normalize( growDir * 0.35f + pushDir * 0.85f );
					pB	= pA + growDir * ( segLen * 0.85f );
				}
				float nextWind = std::min( 1.0f, cur.wind + 0.16f );
				uint32_t idxB  = uint32_t( tr.nodes.size() );
				int rodIdx     = int( tr.rods.size() );
				tr.nodes.push_back( { pB, pB, nextWind } );
				tr.rods.push_back( { cur.nodeIdx, idxB, cur.parentRod, segLen, barkCol, false, false, 1.0f } );
				cur.nodeIdx   = idxB;
				cur.parentRod = rodIdx;
				cur.wind      = nextWind;
				cur.stepLen *= 0.94f;
			} else if ( cmd == 'L' ) {
				glm::vec3 pA = tr.nodes[ cur.nodeIdx ].restPos;
				glm::vec3 r = glm::column( cur.basis, 0 ), u = glm::column( cur.basis, 1 ), f = glm::column( cur.basis, 2 );
				int leafCount = ( localMoist * 0.5f + localFert * 0.5f > 0.65f ) ? 5 : ( tr.geneticVigor < 0.70f ? 3 : 4 );
				float leafMul = ( 1.25f + 0.42f * localMoist + 0.30f * localFert ) * ( 0.85f + 0.22f * tr.geneticVigor );
				for ( int k = 0; k < leafCount; ++k ) {
					glm::vec3 dir = glm::normalize( u * 0.55f + r * ( u01( rng ) - 0.5f ) * 1.8f +
									f * ( u01( rng ) - 0.5f ) * 1.8f + envBias * 0.35f );
					float lLen    = cur.stepLen * leafMul * ( 0.85f + 0.35f * u01( rng ) );
					glm::vec3 pB  = pA + dir * lLen;
					uint32_t idxB = uint32_t( tr.nodes.size() );
					tr.nodes.push_back( { pB, pB, std::min( 1.0f, cur.wind + 0.35f ) } );
					tr.rods.push_back( { cur.nodeIdx, idxB, cur.parentRod, lLen, leafCol * ( 0.82f + 0.32f * u01( rng ) ), false,
							     true, 0.75f } );
				}
			} else if ( cmd == '+' )
				rotLocal( cur.basis, glm::vec3( 0, 0, 1 ), jAng );
			else if ( cmd == '-' )
				rotLocal( cur.basis, glm::vec3( 0, 0, 1 ), -jAng );
			else if ( cmd == '^' )
				rotLocal( cur.basis, glm::vec3( 1, 0, 0 ), jAng );
			else if ( cmd == '&' )
				rotLocal( cur.basis, glm::vec3( 1, 0, 0 ), -jAng );
			else if ( cmd == '/' )
				rotLocal( cur.basis, glm::vec3( 0, 1, 0 ), jAng * 1.5f );
			else if ( cmd == '\\' )
				rotLocal( cur.basis, glm::vec3( 0, 1, 0 ), -jAng * 1.5f );
			else if ( cmd == '[' )
				stack.push_back( cur );
			else if ( cmd == ']' && !stack.empty() ) {
				cur = stack.back();
				stack.pop_back();
			}
		}

		// Exposed riverbank buttresses + rock-wrapping underground roots
		float bankSteepness  = std::hypot( hR - hL, hU - hD ) / 12.0f;
		bool nearWaterOrBank = ( localMoist > 0.72f || bankSteepness > 0.35f );
		std::string rSeq     = tr.isBush ? "R[+RA][-RB]" : ( nearWaterOrBank ? "RR[+RA][-RB][/RA][\\RB][+RA]" : "RR[+RA][-RB][/RA][\\RB]" );
		int rootIters	     = tr.isBush ? 5 : std::min( 12, tr.growthStage / 2 + 5 );
		const char* rProd[]  = { "R[/+RB][\\-RA]", "R[^RA][&RB]", "RR[+RA]", "RR[-RB]" };
		for ( int ri = 0; ri < rootIters && rSeq.size() < 760u; ++ri ) {
			std::string rn;
			for ( char c : rSeq ) {
				if ( c == 'A' || c == 'B' )
					rn += ( u01( rng ) < 0.78f ) ? rProd[ rng() % 4 ] : "R[+R][-R]";
				else
					rn += c;
			}
			rSeq = std::move( rn );
		}

		glm::vec3 rootStartDir =
		    nearWaterOrBank ? glm::normalize( glm::vec3( 0.0f, -0.58f, 0.0f ) + slopeLean * 12.0f ) : glm::vec3( 0.0f, -1.0f, 0.0f );
		glm::vec3 rRight = glm::normalize( glm::cross( rootStartDir, glm::vec3( std::sin( yaw0 ), 0.0f, std::cos( yaw0 ) ) ) );
		glm::mat3 downBasis( rRight, rootStartDir, glm::cross( rRight, rootStartDir ) );
		stack.clear();
		turtleFrame_t rCur{ 0u, -1, downBasis, scaleFactor * ( nearWaterOrBank ? 1.28f : 1.12f ), 0.0f };
		float rootAng = glm::radians( nearWaterOrBank ? 40.0f : 34.0f );

		for ( char cmd : rSeq ) {
			float jAng = rootAng * ( 0.6f + 0.8f * u01( rng ) );
			if ( cmd == 'R' ) {
				glm::vec3 pA  = tr.nodes[ rCur.nodeIdx ].restPos;
				glm::vec3 dir = glm::column( rCur.basis, 1 );
				glm::vec3 pB  = pA + dir * rCur.stepLen;
				if ( std::abs( pB.x ) > 0.485f || std::abs( pB.z ) > 0.485f ) continue;

				uint32_t rx = uint32_t(
				    std::clamp( int( ( pB.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
				uint32_t rz = uint32_t(
				    std::clamp( int( ( pB.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
				float surfAtB = world.exactSurfY[ world.idx( rx, rz ) ] / 256.0f;

				float maxExposure = nearWaterOrBank ? 0.0055f : 0.0018f;
				if ( pB.y > surfAtB + maxExposure ) pB.y = surfAtB + maxExposure * 0.65f;

				if ( world.isInsideRock( pB, 0.0012f ) ) {
					glm::vec3 side =
					    glm::normalize( glm::cross( dir, glm::vec3( 0.0f, 1.0f, 0.0f ) ) + glm::vec3( 0.02f, 0.0f, 0.02f ) );
					glm::vec3 candA =
					    pA + glm::normalize( side * 0.85f + glm::vec3( 0.0f, -0.35f, 0.0f ) ) * ( rCur.stepLen * 0.92f );
					glm::vec3 candB =
					    pA + glm::normalize( -side * 0.85f + glm::vec3( 0.0f, -0.35f, 0.0f ) ) * ( rCur.stepLen * 0.92f );
					if ( !world.isInsideRock( candA, 0.0012f ) )
						pB = candA;
					else if ( !world.isInsideRock( candB, 0.0012f ) )
						pB = candB;
					else
						continue;
				}
				if ( pB.y < 0.014f ) continue;
				uint32_t idxB = uint32_t( tr.nodes.size() );
				int rodIdx    = int( tr.rods.size() );
				tr.nodes.push_back( { pB, pB, 0.0f } );
				tr.rods.push_back( { rCur.nodeIdx, idxB, rCur.parentRod, rCur.stepLen, rootCol, true, false, 1.0f } );
				rCur.nodeIdx   = idxB;
				rCur.parentRod = rodIdx;
				rCur.stepLen *= 0.96f;
			} else if ( cmd == '+' )
				rotLocal( rCur.basis, glm::vec3( 0, 0, 1 ), jAng );
			else if ( cmd == '-' )
				rotLocal( rCur.basis, glm::vec3( 0, 0, 1 ), -jAng );
			else if ( cmd == '^' )
				rotLocal( rCur.basis, glm::vec3( 1, 0, 0 ), jAng );
			else if ( cmd == '&' )
				rotLocal( rCur.basis, glm::vec3( 1, 0, 0 ), -jAng );
			else if ( cmd == '[' )
				stack.push_back( rCur );
			else if ( cmd == ']' && !stack.empty() ) {
				rCur = stack.back();
				stack.pop_back();
			}
		}

		for ( int i = int( tr.rods.size() ) - 1; i >= 0; --i ) {
			int p = tr.rods[ i ].parentRod;
			if ( p >= 0 && p < int( tr.rods.size() ) ) tr.rods[ p ].downstreamWeight += tr.rods[ i ].downstreamWeight;
		}
	}
	bool trySpawnTree( const worldMaps_t& world, float fx, float fz, float initialAge, std::mt19937& rng, bool allowBush ) {
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );
		uint32_t gx = std::min( worldMaps_t::DIM_XZ - 1u, uint32_t( std::clamp( fx, 0.04f, 0.96f ) * float( worldMaps_t::DIM_XZ ) ) );
		uint32_t gz = std::min( worldMaps_t::DIM_XZ - 1u, uint32_t( std::clamp( fz, 0.04f, 0.96f ) * float( worldMaps_t::DIM_XZ ) ) );
		size_t ci   = world.idx( gx, gz );
		if ( world.soilMat[ ci ] == 4u || world.exactSurfY[ ci ] < 16.55f || world.exactSurfY[ ci ] > 54.0f ) return false;

		glm::vec3 wp( fx - 0.5f, world.exactSurfY[ ci ] / 256.0f, fz - 0.5f );
		if ( world.isInsideRock( wp + glm::vec3( 0.0f, 0.002f, 0.0f ), 0.002f ) ) return false;

		bool isBush   = allowBush && ( u01( rng ) < 0.36f );
		float minDist = isBush ? 0.022f : 0.042f;
		for ( const auto& o : trees )
			if ( glm::distance( glm::vec2( o.basePos.x, o.basePos.z ), glm::vec2( wp.x, wp.z ) ) < minDist ) return false;

		float moist	= float( world.soilMoist[ ci ] ) / 255.0f;
		uint8_t species = ( world.exactSurfY[ ci ] < 18.4f && moist > 0.78f )
				      ? 2u
				      : ( world.exactSurfY[ ci ] > 28.0f ? 1u : ( u01( rng ) < 0.65f ? 0u : 3u ) );

		float gVigor	= 0.48f + u01( rng ) * 0.86f;
		int targetStage = std::clamp( int( initialAge * ( isBush ? 5.0f : 8.0f ) * ( 0.75f + 0.35f * gVigor ) ), 2, isBush ? 6 : 9 );
		treeInstance_t tr{
		    wp,	   rng(), species, isBush, 0, std::clamp( 0.65f * gVigor, 0.35f, 1.0f ), gVigor, 0.76f, 0.0f, u01( rng ) * 8.0f,
		    0.30f, "",	  {},	   {} };
		for ( int st = 0; st < targetStage; ++st ) {
			tr.growthStage++;
			expandLSystemStage( tr );
		}
		rebuildTreeSkeleton( tr, world );
		trees.push_back( std::move( tr ) );
		return true;
	}

	void seedForest( const worldMaps_t& world, uint32_t seed, uint32_t maxTrees = 110 ) {
		trees.clear();
		clumps.clear();
		fruits.clear();
		litter.clear();
		std::mt19937 rng( seed ^ 0xA5319E27u );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );

		uint32_t attempts = 0;
		while ( trees.size() < maxTrees && attempts < maxTrees * 24u ) {
			attempts++;
			trySpawnTree( world, 0.06f + u01( rng ) * 0.88f, 0.06f + u01( rng ) * 0.88f, 0.42f + u01( rng ) * 0.58f, rng, true );
		}

		for ( int i = 0; i < 14000; ++i ) {
			float fx    = 0.002f + u01( rng ) * 0.996f;
			float fz    = 0.002f + u01( rng ) * 0.996f;
			uint32_t gx = std::min( worldMaps_t::DIM_XZ - 1u, uint32_t( fx * float( worldMaps_t::DIM_XZ ) ) );
			uint32_t gz = std::min( worldMaps_t::DIM_XZ - 1u, uint32_t( fz * float( worldMaps_t::DIM_XZ ) ) );
			size_t ci   = world.idx( gx, gz );
			if ( world.soilMat[ ci ] == 4u || world.exactSurfY[ ci ] < 16.52f || world.exactSurfY[ ci ] > 48.0f ) continue;

			glm::vec3 wp( fx - 0.5f, world.exactSurfY[ ci ] / 256.0f, fz - 0.5f );
			if ( world.isInsideRock( wp + glm::vec3( 0.0f, 0.001f, 0.0f ), 0.001f ) ) continue;

			float shelter = 0.0f;
			for ( const auto& rk : world.rockHulls ) {
				float d	  = glm::distance( glm::vec2( wp.x, wp.z ), glm::vec2( rk.center.x, rk.center.z ) );
				float rad = std::max( rk.halfExtents.x, rk.halfExtents.z ) * 2.4f + 0.015f;
				if ( d < rad ) shelter = std::max( shelter, 1.0f - ( d / rad ) );
			}
			float clump = 0.5f + 0.35f * std::sin( fx * 14.0f + 0.5f ) * std::cos( fz * 13.0f - 0.7f ) +
				      0.20f * std::cos( fx * 29.0f - fz * 25.0f );
			if ( clump < 0.14f ) continue;
			float moist = float( world.soilMoist[ ci ] ) / 255.0f;
			if ( moist + shelter * 0.35f < 0.24f ) continue;

			float hL      = world.exactSurfY[ world.idx( uint32_t( std::max( 0, int( gx ) - 2 ) ), gz ) ];
			float hR      = world.exactSurfY[ world.idx( uint32_t( std::min( int( worldMaps_t::DIM_XZ ) - 1, int( gx ) + 2 ) ), gz ) ];
			float hD      = world.exactSurfY[ world.idx( gx, uint32_t( std::max( 0, int( gz ) - 2 ) ) ) ];
			float hU      = world.exactSurfY[ world.idx( gx, uint32_t( std::min( int( worldMaps_t::DIM_XZ ) - 1, int( gz ) + 2 ) ) ) ];
			glm::vec3 nrm = glm::normalize( glm::vec3( hL - hR, 4.0f, hD - hU ) );

			bool flower    = ( ( moist + shelter * 0.3f ) > 0.68f && u01( rng ) < 0.25f );
			glm::vec3 fCol = ( i % 3 == 0 )	  ? glm::vec3( 0.96f, 0.84f, 0.22f )
					 : ( i % 3 == 1 ) ? glm::vec3( 0.92f, 0.45f, 0.72f )
							  : glm::vec3( 0.58f, 0.78f, 0.98f );
			float fert     = world.soilFertility[ ci ];
			float dens     = std::clamp( 0.25f + 0.45f * moist + 0.38f * fert + 0.20f * shelter, 0.12f, 1.0f );
			clumps.push_back( { wp, nrm, shelter, std::clamp( moist * 0.75f + shelter * 0.35f, 0.15f, 1.0f ), fert, dens,
					    0.0030f + ( moist * 0.45f + fert * 0.35f + shelter * 0.25f ) * 0.0044f, flower, fCol } );
		}
	}

	bool stepEcosystem( worldMaps_t& world, float dtSec, float growthSpeed, uint32_t frameSeed, bool* outGroundMod = nullptr ) {
		bool groundMod = false;
		if ( growthSpeed <= 0.0f ) return false;
		float dt	= std::min( dtSec, 0.05f ) * growthSpeed;
		bool vegChanged = false;
		std::mt19937 rng( frameSeed ^ 0x4C91E3u );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );

		const size_t initialCount = trees.size();
		int stageUpgradesThisTick = 0;
		for ( size_t idx = 0; idx < initialCount; ++idx ) {
			auto& tr     = trees[ idx ];
			float uptake = 0.0f;
			int rootTips = 0;
			for ( const auto& rod : tr.rods ) {
				if ( !rod.isRoot ) continue;
				rootTips++;
				glm::vec3 tip = tr.nodes[ rod.b ].restPos;
				uint32_t gx   = uint32_t(
				      std::clamp( int( ( tip.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
				uint32_t gz = uint32_t(
				    std::clamp( int( ( tip.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
				size_t ci = world.idx( gx, gz );
				uptake += float( world.soilMoist[ ci ] ) / 255.0f;
				if ( world.aquiferHead[ ci ] >= tip.y * 256.0f - 1.5f ) {
					uptake += 0.45f;
					world.aquiferHead[ ci ] = std::max( world.bedrockY[ ci ], world.aquiferHead[ ci ] - dt * 0.04f );
				}
			}
			uint32_t bgx = uint32_t(
			    std::clamp( int( ( tr.basePos.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
			uint32_t bgz = uint32_t(
			    std::clamp( int( ( tr.basePos.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
			float fertHere	= world.soilFertility[ world.idx( bgx, bgz ) ];
			float avgSupply = ( rootTips > 0 ) ? ( uptake / float( rootTips ) ) : 0.55f;
			tr.waterReserve = std::clamp( tr.waterReserve + dt * ( avgSupply * 0.18f - 0.09f ), 0.0f, 1.0f );
			float targetVig = std::clamp( tr.geneticVigor * ( 0.45f + 0.40f * tr.waterReserve + 0.35f * fertHere ), 0.22f, 1.25f );
			tr.vigor	= glm::mix( tr.vigor, targetVig, std::min( 1.0f, dt * 0.35f ) );
			tr.energy += dt * tr.vigor * ( 0.42f + avgSupply * 0.38f + fertHere * 0.28f );

			int maxStage = tr.isBush ? 15 : 25;
			if ( stageUpgradesThisTick < 2 && tr.growthStage < maxStage && tr.energy >= 2.60f ) {
				stageUpgradesThisTick++;
				tr.energy -= 2.45f;
				tr.growthStage++;
				expandLSystemStage( tr );
				rebuildTreeSkeleton( tr, world );
				vegChanged = true;
			}

			if ( tr.growthStage >= 6 && tr.vigor > 0.65f && fruits.size() < 260u ) {
				tr.seedTimer += dt * ( 1.0f + tr.pollination * 1.5f );
				if ( tr.seedTimer > 10.0f ) {
					tr.seedTimer = 0.0f;
					for ( const auto& rod : tr.rods ) {
						if ( rod.isLeaf && u01( rng ) < 0.22f ) {
							fruits.push_back(
							    { tr.nodes[ rod.b ].restPos, tr.species, 0.5f + u01( rng ) * 0.5f, false } );
							vegChanged = true;
							break;
						}
					}
				}
			}
		}

		if ( !trees.empty() && litter.size() < 260u && u01( rng ) < dt * 2.8f ) {
			auto& tr = trees[ rng() % trees.size() ];
			if ( tr.growthStage >= 5 && tr.rods.size() > 8u ) {
				size_t rIdx    = 2u + ( rng() % ( tr.rods.size() - 2u ) );
				const auto& rd = tr.rods[ rIdx ];
				if ( !rd.isRoot && rd.downstreamWeight <= 2.2f && rd.restLen > 0.0f ) {
					litter.push_back( { tr.nodes[ rd.b ].restPos,
							    glm::vec3( ( u01( rng ) - 0.5f ) * 0.016f, -0.010f, ( u01( rng ) - 0.5f ) * 0.016f ),
							    rd.isLeaf ? glm::mix( rd.color, glm::vec3( 0.68f, 0.45f, 0.14f ), 0.65f ) : rd.color,
							    rd.restLen * 1.3f, 5.5f, u01( rng ) * 6.28f, rd.isLeaf ? 0.07f : 0.12f, rd.isLeaf,
							    false } );
					tr.rods[ rIdx ].restLen = 0.0f;
					vegChanged		= true;
				}
			}
		}

		float windT = float( frameSeed ) * 0.016f;
		size_t lW   = 0;
		for ( size_t i = 0; i < litter.size(); ++i ) {
			auto& lt = litter[ i ];
			lt.life -= dt;
			if ( lt.life <= 0.0f ) continue;
			float gustX = std::sin( windT * 1.4f + lt.pos.z * 9.0f ) * 0.014f + 0.007f;
			float gustZ = std::cos( windT * 1.2f + lt.pos.x * 8.5f ) * 0.011f + 0.004f;
			if ( !lt.settled ) {
				lt.vel.x = glm::mix( lt.vel.x, gustX * ( lt.isLeaf ? 1.5f : 0.6f ), 0.10f );
				lt.vel.z = glm::mix( lt.vel.z, gustZ * ( lt.isLeaf ? 1.5f : 0.6f ), 0.10f );
				lt.vel.y -= 0.11f * dt;
				lt.spin += dt * ( lt.isLeaf ? 5.5f : 2.2f );
			} else {
				// Blow across the ground in gusts until damp soil traps it & it decays into humus
				lt.pos.x += gustX * dt * ( lt.isLeaf ? 0.85f : 0.22f );
				lt.pos.z += gustZ * dt * ( lt.isLeaf ? 0.85f : 0.22f );
				lt.spin += dt * ( lt.isLeaf ? 2.4f : 0.5f );
			}
			lt.pos += lt.vel * dt;
			lt.pos.x = std::clamp( lt.pos.x, -0.485f, 0.485f );
			lt.pos.z = std::clamp( lt.pos.z, -0.485f, 0.485f );

			uint32_t gx =
			    uint32_t( std::clamp( int( ( lt.pos.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
			uint32_t gz =
			    uint32_t( std::clamp( int( ( lt.pos.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
			size_t ci = world.idx( gx, gz );
			float gY  = world.exactSurfY[ ci ] / 256.0f;
			if ( lt.pos.y <= gY + 0.0010f ) {
				lt.pos.y   = gY + 0.0010f;
				lt.vel	   = glm::vec3( 0.0f );
				lt.settled = true;
				// Gradual decay contribution to soil fertility along its ground path
				float pulse = lt.fertilityBoost * dt * 0.45f;
				for ( int dz = -5; dz <= 5; ++dz ) {
					int pz = std::clamp( int( gz ) + dz, 0, int( worldMaps_t::DIM_XZ ) - 1 );
					for ( int dx = -5; dx <= 5; ++dx ) {
						int px	 = std::clamp( int( gx ) + dx, 0, int( worldMaps_t::DIM_XZ ) - 1 );
						float d2 = float( dx * dx + dz * dz );
						if ( d2 <= 25.0f ) {
							size_t fi = world.idx( uint32_t( px ), uint32_t( pz ) );
							world.soilFertility[ fi ] =
							    std::min( 1.45f, world.soilFertility[ fi ] + pulse * ( 1.0f - std::sqrt( d2 ) / 5.0f ) );
						}
					}
				}
				groundMod = true;
			}
			litter[ lW++ ] = lt;
		}
		litter.resize( lW );

		uint32_t phase = frameSeed & 15u;
		for ( size_t i = phase; i < clumps.size(); i += 16u ) {
			auto& cl = clumps[ i ];
			uint32_t gx =
			    uint32_t( std::clamp( int( ( cl.pos.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
			uint32_t gz =
			    uint32_t( std::clamp( int( ( cl.pos.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
			size_t ci   = world.idx( gx, gz );
			cl.pos.y    = world.exactSurfY[ ci ] / 256.0f;
			float moist = float( world.soilMoist[ ci ] ) / 255.0f;
			float fert  = world.soilFertility[ ci ];
			float nextL = std::clamp( moist * 0.72f + cl.shelter * 0.30f, 0.15f, 1.0f );
			float nextD = std::clamp( 0.22f + 0.45f * moist + 0.40f * fert + 0.18f * cl.shelter, 0.10f, 1.0f );
			if ( std::abs( nextL - cl.lushness ) > 0.04f || std::abs( fert - cl.fertility ) > 0.04f ||
			     std::abs( nextD - cl.density ) > 0.04f ) {
				cl.lushness  = nextL;
				cl.fertility = fert;
				cl.density   = nextD;
				vegChanged   = true;
			}
			if ( world.soilMat[ ci ] == 3u ) {
				float fert01 = std::clamp( ( fert - 0.20f ) / 1.15f, 0.0f, 1.0f );
				glm::vec3 targetCol =
				    glm::mix( glm::mix( glm::vec3( 0.24f, 0.29f, 0.09f ), glm::vec3( 0.07f, 0.34f, 0.10f ), fert01 ),
					      glm::vec3( 0.06f, 0.22f, 0.09f ), std::clamp( ( moist - 0.58f ) * 1.85f, 0.0f, 0.75f ) );
				if ( glm::distance( world.surfColor[ ci ], targetCol ) > 0.015f ) {
					for ( int dz = -2; dz <= 2; ++dz )
						for ( int dx = -2; dx <= 2; ++dx ) {
							size_t ki =
							    world.idx( uint32_t( std::clamp( int( gx ) + dx, 0, int( worldMaps_t::DIM_XZ ) - 1 ) ),
								       uint32_t( std::clamp( int( gz ) + dz, 0, int( worldMaps_t::DIM_XZ ) - 1 ) ) );
							if ( world.soilMat[ ki ] == 3u )
								world.surfColor[ ki ] = glm::mix( world.surfColor[ ki ], targetCol, 0.35f );
						}
					groundMod = true;
				}
			}
		}

		fruits.erase( std::remove_if( fruits.begin(), fruits.end(), []( const canopyFruit_t& f ) { return f.eaten; } ), fruits.end() );
		if ( outGroundMod && groundMod ) *outGroundMod = true;
		return vegChanged;
	}
	static glm::vec3 evalWindPos( const treeNode_t& nd, float elapsedSec ) {
		if ( nd.windWeight <= 1e-4f ) return nd.restPos;
		float w	   = nd.windWeight * 0.0028f;
		float gust = std::sin( elapsedSec * 1.45f + nd.restPos.x * 7.5f + nd.restPos.z * 6.2f ) +
			     0.45f * std::cos( elapsedSec * 3.1f + nd.restPos.y * 16.0f );
		float cross = std::cos( elapsedSec * 1.15f + nd.restPos.z * 7.5f - nd.restPos.x * 5.8f );
		return nd.restPos + glm::vec3( gust * w, -std::abs( gust ) * w * 0.22f, cross * w );
	}

	void buildWoodAndLeafMeshes( bool hideGround, float elapsedSec, std::vector< meshVertex_t >& outVerts ) const {
		float curWindW = 0.0f;
		auto pushTri   = [ & ]( glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 col ) {
			  glm::vec3 n = glm::normalize( glm::cross( b - a, c - a ) );
			  outVerts.push_back( { a, n, col, curWindW * 0.5f } );
			  outVerts.push_back( { b, n, col * 0.94f, curWindW } );
			  outVerts.push_back( { c, n, col * 1.05f, curWindW } );
		};

		for ( const auto& tr : trees ) {
			if ( tr.nodes.empty() || tr.rods.empty() ) continue;
			bool stout	= ( ( tr.seed % 7u ) == 0u );
			float baseScale = tr.isBush ? 0.00014f : ( stout ? 0.00029f : 0.00021f );
			float crownMaxR = tr.isBush ? 0.032f : 0.085f;
			float stress	= std::clamp( 1.0f - tr.vigor, 0.0f, 1.0f );
			glm::vec3 autumnTint( 0.84f, 0.54f, 0.14f );

			for ( const auto& r : tr.rods ) {
				if ( !r.isRoot && hideGround ) continue;
				if ( r.isRoot && !hideGround ) {
					if ( tr.nodes[ r.a ].restPos.y < tr.basePos.y - 0.0045f &&
					     tr.nodes[ r.b ].restPos.y < tr.basePos.y - 0.0045f )
						continue;
				}
				if ( r.isRoot && !hideGround ) {
					if ( tr.nodes[ r.a ].restPos.y < tr.basePos.y - 0.0045f &&
					     tr.nodes[ r.b ].restPos.y < tr.basePos.y - 0.0045f )
						continue;
				}
				glm::vec3 pA = tr.nodes[ r.a ].restPos;
				glm::vec3 pB = tr.nodes[ r.b ].restPos;
				float wB = curWindW = tr.nodes[ r.b ].windWeight;
				glm::vec3 seg	    = pB - pA;
				float sLen	    = glm::length( seg );
				if ( sLen <= 1e-5f || r.restLen <= 0.0f ) continue;

				glm::vec3 rel  = pB - tr.basePos;
				glm::vec3 cRel = rel - glm::vec3( 0.0f, tr.isBush ? 0.014f : 0.042f, 0.0f );
				float radialOut =
				    std::clamp( glm::length( cRel / glm::vec3( crownMaxR, crownMaxR * 1.15f, crownMaxR ) ), 0.0f, 1.0f );
				float sunSide = 0.5f + 0.5f * glm::dot( glm::normalize( cRel + glm::vec3( 0.0f, 0.01f, 0.0f ) ),
									glm::normalize( glm::vec3( 0.45f, 0.85f, 0.35f ) ) );
				float crownAO = r.isRoot ? 0.82f : ( 0.16f + 0.56f * radialOut + 0.32f * radialOut * sunSide );

				if ( r.isLeaf ) {
					glm::vec3 fwd  = seg / sLen;
					glm::vec3 side = glm::normalize( glm::cross( fwd, glm::vec3( 0.17f, 0.96f, 0.21f ) ) );
					glm::vec3 up   = glm::normalize(
					      glm::mix( glm::cross( side, fwd ), glm::normalize( cRel + glm::vec3( 0.0f, 0.02f, 0.0f ) ), 0.55f ) );
					float w	      = sLen * 1.28f;
					glm::vec3 tip = pA + fwd * ( sLen * 1.48f ) + up * ( sLen * 0.14f );
					glm::vec3 bL  = pA - side * ( w * 0.65f );
					glm::vec3 bR  = pA + side * ( w * 0.65f );
					glm::vec3 col = glm::mix( r.color, autumnTint, stress * 0.65f ) * crownAO;

					// 2-sided diamond leaf card
					glm::vec3 lSun = glm::normalize( glm::vec3( 0.45f, 0.85f, 0.35f ) );
					float shadeTop = 0.48f + 0.68f * std::max( 0.0f, glm::dot( up, lSun ) );
					float shadeBot = 0.38f + 0.26f * std::max( 0.0f, glm::dot( -up, lSun ) );
					outVerts.push_back( { bL, up, col * ( shadeTop * 0.76f ), wB * 0.6f } );
					outVerts.push_back( { bR, up, col * ( shadeTop * 0.84f ), wB * 0.6f } );
					outVerts.push_back( { tip, up, col * ( shadeTop * 1.16f ), wB } );
					outVerts.push_back( { bR, -up, col * ( shadeBot * 0.88f ), wB * 0.6f } );
					outVerts.push_back( { bL, -up, col * ( shadeBot * 0.96f ), wB * 0.6f } );
					outVerts.push_back( { tip, -up, col * ( shadeBot * 1.08f ), wB } );
				} else {
					glm::vec3 ax  = seg / sLen;
					glm::vec3 ref = ( std::abs( ax.y ) < 0.9f ) ? glm::vec3( 0, 1, 0 ) : glm::vec3( 1, 0, 0 );
					glm::vec3 u   = glm::normalize( glm::cross( ax, ref ) );
					glm::vec3 v   = glm::cross( ax, u );

					float rB      = std::clamp( baseScale * std::sqrt( r.downstreamWeight ), 0.00018f, 0.0028f );
					float parentW = ( r.parentRod >= 0 && r.parentRod < int( tr.rods.size() ) )
							    ? tr.rods[ size_t( r.parentRod ) ].downstreamWeight
							    : r.downstreamWeight;
					float rA = ( r.parentRod >= 0 ) ? std::clamp( baseScale * std::sqrt( parentW ), rB, 0.0031f ) : rB * 1.24f;

					glm::vec3 d0 = u, d1 = -0.5f * u + 0.866025f * v, d2 = -0.5f * u - 0.866025f * v;
					glm::vec3 a0 = pA + d0 * rA, a1 = pA + d1 * rA, a2 = pA + d2 * rA;
					glm::vec3 b0 = pB + d0 * rB, b1 = pB + d1 * rB, b2 = pB + d2 * rB;
					glm::vec3 col = r.color * crownAO;

					glm::vec3 sunDir = glm::normalize( glm::vec3( 0.45f, 0.85f, 0.35f ) );
					float s01	 = 0.72f + 0.34f * std::max( 0.0f, glm::dot( glm::normalize( d0 + d1 ), sunDir ) );
					float s12	 = 0.72f + 0.34f * std::max( 0.0f, glm::dot( glm::normalize( d1 + d2 ), sunDir ) );
					float s20	 = 0.72f + 0.34f * std::max( 0.0f, glm::dot( glm::normalize( d2 + d0 ), sunDir ) );
					if ( r.isRoot && hideGround ) {
						glm::vec3 rn( 0.0f, -1.0f, 0.0f );
						outVerts.push_back( { a0, rn, col } );
						outVerts.push_back( { b1, rn, col } );
						outVerts.push_back( { a1, rn, col } );
						outVerts.push_back( { a0, rn, col } );
						outVerts.push_back( { b0, rn, col } );
						outVerts.push_back( { b1, rn, col } );
					} else {
						pushTri( a0, b1, a1, col * s01 );
						pushTri( a0, b0, b1, col * s01 );
						pushTri( a1, b2, a2, col * s12 );
						pushTri( a1, b1, b2, col * s12 );
						pushTri( a2, b0, a0, col * s20 );
						pushTri( a2, b2, b0, col * s20 );
					}
				}
			}
		}
	}
}
}
void buildLitterAndFruitMesh( bool hideGround, std::vector< meshVertex_t >& outVerts ) const {
	if ( hideGround ) return;
	for ( const auto& lt : litter ) {
		float r	   = std::max( 0.0013f, lt.len * 0.55f );
		float fade = std::clamp( lt.life / 1.8f, 0.20f, 1.0f );
		glm::vec3 d( std::cos( lt.spin ) * r, 0.0004f, std::sin( lt.spin ) * r );
		glm::vec3 s( -d.z * 0.45f, 0.0003f, d.x * 0.45f );
		glm::vec3 c = glm::mix( glm::vec3( 0.24f, 0.16f, 0.08f ), lt.color, fade );
		outVerts.push_back( { lt.pos - d, { 0, 1, 0 }, c } );
		outVerts.push_back( { lt.pos + d, { 0, 1, 0 }, c * 1.1f } );
		outVerts.push_back( { lt.pos + s, { 0, 1, 0 }, c * 0.9f } );
	}
	for ( const auto& fr : fruits ) {
		if ( fr.eaten ) continue;
		float r	      = 0.0018f;
		glm::vec3 col = ( fr.species == 1u )   ? glm::vec3( 0.55f, 0.34f, 0.16f )
				: ( fr.species == 2u ) ? glm::vec3( 0.95f, 0.78f, 0.18f )
						       : glm::vec3( 0.92f, 0.20f, 0.24f );
		glm::vec3 n( 0, 1, 0 );
		outVerts.push_back( { fr.pos + glm::vec3( -r, 0, -r ), n, col } );
		outVerts.push_back( { fr.pos + glm::vec3( r, 0, -r ), n, col * 0.92f } );
		outVerts.push_back( { fr.pos + glm::vec3( 0, r * 1.5f, r ), n, col * 1.15f } );
	}
}

void emitAyleidSpringRuin( glm::vec3 center, float elapsedSec, std::vector< meshVertex_t >& outVerts ) const {
	auto pushQuad = [ & ]( glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 col ) {
		glm::vec3 n = glm::normalize( glm::cross( b - a, c - a ) );
		outVerts.push_back( { a, n, col } );
		outVerts.push_back( { c, n, col * 1.05f } );
		outVerts.push_back( { b, n, col * 0.96f } );
		outVerts.push_back( { a, n, col } );
		outVerts.push_back( { d, n, col * 0.92f } );
		outVerts.push_back( { c, n, col * 1.05f } );
	};
	glm::vec3 marble( 0.84f, 0.85f, 0.82f ), goldTrim( 0.76f, 0.66f, 0.36f );
	float R = 0.022f, rIn = 0.014f, hBase = 0.006f;
	for ( int i = 0; i < 8; ++i ) {
		float a0 = float( i ) * 0.785398f, a1 = float( i + 1 ) * 0.785398f;
		glm::vec3 d0( std::cos( a0 ), 0.0f, std::sin( a0 ) ), d1( std::cos( a1 ), 0.0f, std::sin( a1 ) );
		pushQuad( center + d0 * R, center + d1 * R, center + d1 * R + glm::vec3( 0, hBase, 0 ), center + d0 * R + glm::vec3( 0, hBase, 0 ),
			  marble );
		pushQuad( center + d0 * rIn + glm::vec3( 0, hBase, 0 ), center + d1 * rIn + glm::vec3( 0, hBase, 0 ),
			  center + d1 * R + glm::vec3( 0, hBase, 0 ), center + d0 * R + glm::vec3( 0, hBase, 0 ), goldTrim );
	}
	for ( int p = 0; p < 4; ++p ) {
		float ang    = float( p ) * 1.570796f + 0.785398f;
		glm::vec3 pc = center + glm::vec3( std::cos( ang ), 0.0f, std::sin( ang ) ) * ( R * 0.88f );
		float pw = 0.0028f, ph = ( p == 2 ) ? 0.022f : 0.036f, pt = pw * 0.62f;
		glm::vec3 b00 = pc + glm::vec3( -pw, 0, -pw ), b10 = pc + glm::vec3( pw, 0, -pw );
		glm::vec3 b11 = pc + glm::vec3( pw, 0, pw ), b01 = pc + glm::vec3( -pw, 0, pw );
		glm::vec3 t00 = pc + glm::vec3( -pt, ph, -pt ), t10 = pc + glm::vec3( pt, ph, -pt );
		glm::vec3 t11 = pc + glm::vec3( pt, ph, pt ), t01 = pc + glm::vec3( -pt, ph, pt );
		pushQuad( b00, b10, t10, t00, marble * 0.94f );
		pushQuad( b10, b11, t11, t10, marble * 0.88f );
		pushQuad( b11, b01, t01, t11, marble * 0.80f );
		pushQuad( b01, b00, t00, t01, marble * 0.86f );
		pushQuad( t00, t10, t11, t01, goldTrim );
	}
	float bob = 0.028f + 0.0025f * std::sin( elapsedSec * 3.2f );
	glm::vec3 crys( 0.24f, 0.82f, 1.0f ), top = center + glm::vec3( 0, bob + 0.006f, 0 ), bot = center + glm::vec3( 0, bob - 0.006f, 0 );
	for ( int i = 0; i < 4; ++i ) {
		float a0 = float( i ) * 1.5708f + elapsedSec, a1 = a0 + 1.5708f;
		glm::vec3 p0 = center + glm::vec3( std::cos( a0 ) * 0.003f, bob, std::sin( a0 ) * 0.003f );
		glm::vec3 p1 = center + glm::vec3( std::cos( a1 ) * 0.003f, bob, std::sin( a1 ) * 0.003f );
		outVerts.push_back( { top, { 0, 1, 0 }, crys * 1.25f } );
		outVerts.push_back( { p1, { 0, 1, 0 }, crys } );
		outVerts.push_back( { p0, { 0, 1, 0 }, crys * 0.9f } );
		outVerts.push_back( { bot, { 0, -1, 0 }, crys * 0.75f } );
		outVerts.push_back( { p0, { 0, -1, 0 }, crys * 0.9f } );
		outVerts.push_back( { p1, { 0, -1, 0 }, crys } );
	}
}

void buildGroundcoverMesh( bool hideGround, float elapsedSec, glm::vec3 sunDir, std::vector< meshVertex_t >& outVerts ) const {
	if ( hideGround ) return;
	outVerts.reserve( outVerts.size() + clumps.size() * 18u );
	for ( size_t ci = 0; ci < clumps.size(); ++ci ) {
		const auto& cl	 = clumps[ ci ];
		float sunExp	 = std::clamp( glm::dot( cl.normal, sunDir ) * ( 1.0f - 0.55f * cl.shelter ), 0.0f, 1.0f );
		float fert01	 = std::clamp( ( cl.fertility - 0.20f ) / 1.15f, 0.0f, 1.0f );
		glm::vec3 sunTip = glm::mix( glm::vec3( 0.18f, 0.27f, 0.07f ), glm::vec3( 0.09f, 0.29f, 0.07f ), fert01 );
		glm::vec3 shdTip = glm::mix( glm::vec3( 0.08f, 0.16f, 0.05f ), glm::vec3( 0.05f, 0.18f, 0.06f ), fert01 );
		glm::vec3 cTip	 = glm::mix( shdTip, sunTip, sunExp ) * ( 0.74f + 0.30f * cl.lushness );
		glm::vec3 cRoot	 = cTip * 0.45f;
		float hBase	 = cl.baseHeight * ( 0.55f + 0.65f * cl.density );
		glm::vec3 n	 = glm::normalize( cl.normal + glm::vec3( 0.0f, 0.75f, 0.0f ) );
		int blades	 = std::clamp( int( std::round( 1.0f + cl.density * 6.0f ) ), 1, 7 );
		uint32_t hSeed	 = uint32_t( ci ) * 2654435761u;

		float gust =
		    std::sin( elapsedSec * 1.45f + cl.pos.x * 7.5f + cl.pos.z * 6.2f ) + 0.45f * std::cos( elapsedSec * 3.1f + cl.pos.x * 16.0f );
		float cross = std::cos( elapsedSec * 1.15f + cl.pos.z * 7.5f - cl.pos.x * 5.8f );

		for ( int b = 0; b < blades; ++b ) {
			hSeed	     = hSeed * 1664525u + 1013904223u;
			float u1     = float( hSeed & 0xFFFFu ) / 65535.0f;
			float u2     = float( ( hSeed >> 16 ) & 0xFFFFu ) / 65535.0f;
			float ang    = float( b ) * ( 6.283185f / float( blades ) ) + ( u1 - 0.5f ) * 0.85f;
			float rad    = std::sqrt( u2 ) * 0.0080f;
			glm::vec3 bp = cl.pos + glm::vec3( std::cos( ang ) * rad, -0.0004f, std::sin( ang ) * rad );

			float bh    = hBase * ( 0.65f + 0.60f * u1 );
			float wBase = 0.0015f * ( 0.85f + 0.45f * u2 );
			float droop = ( 0.32f + 0.36f * u2 ) * bh;
			float sway  = bh * 0.24f * ( 0.75f + 0.5f * u1 );
			glm::vec3 outDir( std::cos( ang ), 0.0f, std::sin( ang ) );
			glm::vec3 side( -outDir.z * wBase, 0.0f, outDir.x * wBase );
			glm::vec3 tip = bp + outDir * droop + glm::vec3( 0.0f, bh, 0.0f );

			outVerts.push_back( { bp - side, n, cRoot } );
			outVerts.push_back( { bp + side, n, cRoot * 1.08f } );
			outVerts.push_back( { tip, n, cTip, sway / 0.0028f } );
		}
		if ( cl.hasFlower ) {
			float fr      = 0.0013f;
			float sway    = hBase * 0.24f;
			glm::vec3 top = cl.pos + glm::vec3( gust * sway, hBase * 1.08f, cross * sway );
			outVerts.push_back( { top + glm::vec3( -fr, 0, -fr ), glm::vec3( 0, 1, 0 ), cl.flowerColor * 0.78f } );
			outVerts.push_back( { top + glm::vec3( fr, 0, -fr ), glm::vec3( 0, 1, 0 ), cl.flowerColor * 0.78f } );
			outVerts.push_back( { top + glm::vec3( 0, fr * 0.6f, fr ), glm::vec3( 0, 1, 0 ), cl.flowerColor * 0.90f } );
		}
	}
}
}
;

#endif
