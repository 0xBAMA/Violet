// =============================================================================
// mpmSoil.h - MLS-MPM Cutbank Soil Slumping & Rain/Pour Splash Particles
// =============================================================================
#ifndef MPMSOIL_H
#define MPMSOIL_H

#include "worldGen.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <random>
#include <vector>

struct mpmParticle_t {
	glm::vec3 pos; // Grid coordinates: x, z in [0, DIM_XZ), y in elevation units
	glm::vec3 vel;
	glm::mat2 C; // Affine APIC velocity gradient
	float mass;
	float wetness; // 0 = dry soil, 1 = saturated mud/water
	uint8_t kind;  // 0 = slumped soil/mud, 1 = water splash droplet
};

struct mpmSoilSim_t {
	static constexpr uint32_t GRID_N = 96; // 8x8 world cells per MPM node
	std::vector< mpmParticle_t > particles;
	std::vector< glm::vec3 > gridMom; // vx, vy, vz accumulated momentum
	std::vector< float > gridMass;

	void init() {
		particles.clear();
		gridMom.assign( size_t( GRID_N ) * GRID_N, glm::vec3( 0.0f ) );
		gridMass.assign( size_t( GRID_N ) * GRID_N, 0.0f );
	}

	void spawnSplash( glm::vec3 worldPos, float surfYUnits, uint32_t seed ) {
		if ( particles.size() > 1800u ) return;
		std::mt19937 rng( seed );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );
		float gx = ( worldPos.x + 0.5f ) * float( worldMaps_t::DIM_XZ );
		float gz = ( worldPos.z + 0.5f ) * float( worldMaps_t::DIM_XZ );
		for ( int i = 0; i < 4; ++i ) {
			float ang = u01( rng ) * 6.28318f;
			float spd = 6.0f + u01( rng ) * 14.0f;
			particles.push_back( { glm::vec3( gx, surfYUnits + 0.35f, gz ),
					       glm::vec3( std::cos( ang ) * spd, 8.0f + u01( rng ) * 10.0f, std::sin( ang ) * spd ),
					       glm::mat2( 0.0f ), 0.35f, 1.0f, 1u } );
		}
	}

	bool step( worldMaps_t& world, float dtSec, float rainRate, uint32_t frameSeed ) {
		float dt	= std::min( dtSec, 0.025f );
		bool terrainMod = false;
		std::mt19937 rng( frameSeed ^ 0x91E377B5u );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );

		// 1. Trigger cutbank & rain-soaked slope slumping into MPM soil particles
		if ( particles.size() < 1600u ) {
			float angleThresh = std::max( 0.65f, 1.35f - rainRate * 2.5f );
			for ( int sample = 0; sample < 64; ++sample ) {
				uint32_t gx = 6u + ( rng() % ( worldMaps_t::DIM_XZ - 12u ) );
				uint32_t gz = 6u + ( rng() % ( worldMaps_t::DIM_XZ - 12u ) );
				size_t ci   = world.idx( gx, gz );
				if ( world.soilMat[ ci ] == 4u ) continue;

				float hC    = world.exactSurfY[ ci ];
				float moist = float( world.soilMoist[ ci ] ) / 255.0f;
				float crit  = angleThresh * ( 1.35f - 0.55f * moist );

				float hL = world.exactSurfY[ world.idx( gx - 2u, gz ) ];
				float hR = world.exactSurfY[ world.idx( gx + 2u, gz ) ];
				float hD = world.exactSurfY[ world.idx( gx, gz - 2u ) ];
				float hU = world.exactSurfY[ world.idx( gx, gz + 2u ) ];

				glm::vec2 grad( ( hR - hL ) * 0.25f, ( hU - hD ) * 0.25f );
				float slope = glm::length( grad );
				if ( slope > crit && hC > world.bedrockY[ ci ] + 1.5f ) {
					float detach = std::min( 0.38f, ( slope - crit ) * 0.28f );
					for ( int dz = -1; dz <= 1; ++dz ) {
						for ( int dx = -1; dx <= 1; ++dx ) {
							size_t k = world.idx( uint32_t( int( gx ) + dx ), uint32_t( int( gz ) + dz ) );
							world.exactSurfY[ k ] =
							    std::max( world.bedrockY[ k ] + 0.5f, world.exactSurfY[ k ] - detach * 0.5f );
							world.soilMat[ k ]   = 2u;
							world.surfColor[ k ] = glm::vec3( 0.42f, 0.28f, 0.17f );
						}
					}
					glm::vec2 slideDir = -glm::normalize( grad );
					particles.push_back( { glm::vec3( float( gx ), hC + 0.15f, float( gz ) ),
							       glm::vec3( slideDir.x * 12.0f, -1.5f, slideDir.y * 12.0f ), glm::mat2( 0.0f ),
							       detach * 2.5f, moist, 0u } );
					terrainMod = true;
				}
			}
		}

		if ( particles.empty() ) return terrainMod;

		// 2. MLS-MPM P2G (Quadratic B-spline weights on 96x96 grid)
		std::fill( gridMom.begin(), gridMom.end(), glm::vec3( 0.0f ) );
		std::fill( gridMass.begin(), gridMass.end(), 0.0f );
		const float invCell = float( GRID_N ) / float( worldMaps_t::DIM_XZ );

		for ( const auto& p : particles ) {
			glm::vec2 gp	 = glm::vec2( p.pos.x, p.pos.z ) * invCell;
			glm::ivec2 b	 = glm::ivec2( glm::floor( gp - 0.5f ) );
			glm::vec2 fx	 = gp - glm::vec2( b );
			glm::vec2 w[ 3 ] = { 0.5f * glm::pow( 1.5f - fx, glm::vec2( 2.0f ) ), 0.75f - glm::pow( fx - 1.0f, glm::vec2( 2.0f ) ),
					     0.5f * glm::pow( fx - 0.5f, glm::vec2( 2.0f ) ) };

			for ( int j = 0; j < 3; ++j ) {
				int ny = std::clamp( b.y + j, 0, int( GRID_N ) - 1 );
				for ( int i = 0; i < 3; ++i ) {
					int nx	       = std::clamp( b.x + i, 0, int( GRID_N ) - 1 );
					float wt       = w[ i ].x * w[ j ].y;
					glm::vec2 dpos = ( glm::vec2( b.x + i, b.y + j ) - gp ) / invCell;
					glm::vec2 aff  = p.C * dpos;
					size_t gi      = size_t( ny ) * GRID_N + size_t( nx );
					gridMass[ gi ] += wt * p.mass;
					gridMom[ gi ] += wt * p.mass * ( p.vel + glm::vec3( aff.x, 0.0f, aff.y ) );
				}
			}
		}

		// 3. Grid velocity normalization & viscoplastic mud damping
		for ( size_t i = 0; i < gridMass.size(); ++i ) {
			if ( gridMass[ i ] > 1e-5f ) {
				gridMom[ i ] = ( gridMom[ i ] / gridMass[ i ] ) * 0.94f;
			}
		}

		// 4. G2P Advection, Gravity & Talus Deposition
		size_t write = 0;
		for ( size_t idx = 0; idx < particles.size(); ++idx ) {
			auto& p		 = particles[ idx ];
			glm::vec2 gp	 = glm::vec2( p.pos.x, p.pos.z ) * invCell;
			glm::ivec2 b	 = glm::ivec2( glm::floor( gp - 0.5f ) );
			glm::vec2 fx	 = gp - glm::vec2( b );
			glm::vec2 w[ 3 ] = { 0.5f * glm::pow( 1.5f - fx, glm::vec2( 2.0f ) ), 0.75f - glm::pow( fx - 1.0f, glm::vec2( 2.0f ) ),
					     0.5f * glm::pow( fx - 0.5f, glm::vec2( 2.0f ) ) };

			glm::vec3 newVel( 0.0f );
			glm::mat2 newC( 0.0f );
			for ( int j = 0; j < 3; ++j ) {
				int ny = std::clamp( b.y + j, 0, int( GRID_N ) - 1 );
				for ( int i = 0; i < 3; ++i ) {
					int nx	       = std::clamp( b.x + i, 0, int( GRID_N ) - 1 );
					float wt       = w[ i ].x * w[ j ].y;
					glm::vec3 gv   = gridMom[ size_t( ny ) * GRID_N + size_t( nx ) ];
					glm::vec2 dpos = ( glm::vec2( b.x + i, b.y + j ) - gp ) / invCell;
					newVel += wt * gv;
					newC += 4.0f * wt * invCell * glm::outerProduct( glm::vec2( gv.x, gv.z ), dpos );
				}
			}

			newVel.y -= 28.0f * dt;
			p.vel = newVel;
			p.C   = newC;
			p.pos += p.vel * dt;

			uint32_t gx   = uint32_t( std::clamp( int( p.pos.x ), 1, int( worldMaps_t::DIM_XZ ) - 2 ) );
			uint32_t gz   = uint32_t( std::clamp( int( p.pos.z ), 1, int( worldMaps_t::DIM_XZ ) - 2 ) );
			size_t ci     = world.idx( gx, gz );
			float groundY = world.exactSurfY[ ci ];

			if ( p.pos.y <= groundY ) {
				if ( p.kind == 1u ) {
					world.soilMoist[ ci ] = 255u;
					continue; // Splash droplet absorbed into soil
				}
				p.pos.y = groundY;
				p.vel.x *= 0.68f;
				p.vel.z *= 0.68f;
				p.vel.y = 0.0f;

				// Deposit slumped soil onto talus apron once slowed down
				if ( glm::length( glm::vec2( p.vel.x, p.vel.z ) ) < 2.2f ) {
					float dep = p.mass * 0.22f;
					for ( int dz = -1; dz <= 1; ++dz ) {
						for ( int dx = -1; dx <= 1; ++dx ) {
							size_t k = world.idx( uint32_t( int( gx ) + dx ), uint32_t( int( gz ) + dz ) );
							world.exactSurfY[ k ] += dep * ( dx == 0 && dz == 0 ? 0.45f : 0.07f );
							world.surfColor[ k ] =
							    glm::mix( world.surfColor[ k ], glm::vec3( 0.36f, 0.25f, 0.15f ), 0.55f );
						}
					}
					terrainMod = true;
					continue;
				}
			}
			particles[ write++ ] = p;
		}
		particles.resize( write );
		return terrainMod;
	}

	void buildParticleMesh( bool hideGround, std::vector< meshVertex_t >& outVerts ) const {
		if ( hideGround ) return;
		for ( const auto& p : particles ) {
			glm::vec3 c( p.pos.x / float( worldMaps_t::DIM_XZ ) - 0.5f, ( p.pos.y + 0.18f ) / 256.0f,
				     p.pos.z / float( worldMaps_t::DIM_XZ ) - 0.5f );
			float r	      = ( p.kind == 1u ) ? 0.0014f : ( 0.0016f + p.mass * 0.0012f );
			glm::vec3 col = ( p.kind == 1u ) ? glm::vec3( 0.48f, 0.84f, 0.98f )
							 : glm::mix( glm::vec3( 0.44f, 0.31f, 0.19f ), glm::vec3( 0.25f, 0.17f, 0.10f ), p.wetness );
			glm::vec3 n( 0.0f, 1.0f, 0.0f );
			outVerts.push_back( { c + glm::vec3( -r, 0, -r ), n, col } );
			outVerts.push_back( { c + glm::vec3( r, 0, -r ), n, col * 0.92f } );
			outVerts.push_back( { c + glm::vec3( 0, r * 1.4f, r ), n, col * 1.08f } );
		}
	}
};

#endif
