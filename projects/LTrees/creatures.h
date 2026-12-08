// =============================================================================
// creatures.h - 3 Biological Guilds (Diggers, Fliers, Swimmers) & Tuber Scent
// =============================================================================
#ifndef CREATURES_H
#define CREATURES_H

#include "trees.h"
#include "worldGen.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <random>
#include <vector>

struct rootTuber_t {
	glm::vec3 pos;
	float nutrition; // 0.2 .. 1.0
	bool harvested;
};

struct creature_t {
	glm::vec3 pos;
	glm::vec3 vel;
	uint8_t guild; // 0 = Digger, 1 = Flier, 2 = Swimmer
	float energy;
	float seedPayload; // > 0 when carrying eaten fruit/tuber seeds to plant
	uint8_t carriedSpecies;
	float phase;
};

struct creatureSystem_t {
	static constexpr uint32_t SCENT_N = 64;
	std::vector< float > scentGrid;
	std::vector< rootTuber_t > tubers;
	std::vector< creature_t > creatures;

	void init( const worldMaps_t& world, const std::vector< float >& hydroDepth, uint32_t hydroW, const forestSystem_t& forest, uint32_t seed ) {
		scentGrid.assign( size_t( SCENT_N ) * SCENT_N, 0.0f );
		tubers.clear();
		creatures.clear();
		std::mt19937 rng( seed ^ 0x5B2E91C3u );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );

		// Spawn underground tubers near tree roots
		for ( const auto& tr : forest.trees ) {
			if ( u01( rng ) > 0.55f ) continue;
			float ang = u01( rng ) * 6.28318f;
			float rad = 0.008f + u01( rng ) * 0.016f;
			glm::vec3 tp( std::clamp( tr.basePos.x + std::cos( ang ) * rad, -0.46f, 0.46f ), tr.basePos.y - 0.004f,
				      std::clamp( tr.basePos.z + std::sin( ang ) * rad, -0.46f, 0.46f ) );
			tubers.push_back( { tp, 0.65f + u01( rng ) * 0.35f, false } );
		}

		// 1. Diggers (14 ground foragers)
		for ( int i = 0; i < 14; ++i ) {
			float fx    = 0.12f + u01( rng ) * 0.76f;
			float fz    = 0.12f + u01( rng ) * 0.76f;
			uint32_t gx = uint32_t( fx * float( worldMaps_t::DIM_XZ ) );
			uint32_t gz = uint32_t( fz * float( worldMaps_t::DIM_XZ ) );
			float sy    = world.exactSurfY[ world.idx( gx, gz ) ] / 256.0f;
			creatures.push_back( { glm::vec3( fx - 0.5f, sy, fz - 0.5f ), glm::vec3( 0.0f ), 0u, 0.8f, 0.0f, 0u, u01( rng ) * 6.28f } );
		}

		// 2. Fliers (18 canopy pollinators & fruit birds)
		for ( int i = 0; i < 18; ++i ) {
			float fx = 0.10f + u01( rng ) * 0.80f;
			float fz = 0.10f + u01( rng ) * 0.80f;
			creatures.push_back( { glm::vec3( fx - 0.5f, 0.16f + u01( rng ) * 0.06f, fz - 0.5f ),
					       glm::vec3( std::cos( float( i ) ) * 0.03f, 0.0f, std::sin( float( i ) ) * 0.03f ), 1u, 0.85f, 0.0f, 0u,
					       u01( rng ) * 6.28f } );
		}

		// 3. Swimmers (16 stream & pond fish/amphibians)
		for ( uint32_t gz = 16; gz < worldMaps_t::DIM_XZ - 16 && creatures.size() < 48; gz += 20 ) {
			for ( uint32_t gx = 16; gx < worldMaps_t::DIM_XZ - 16 && creatures.size() < 48; gx += 20 ) {
				size_t ci = world.idx( gx, gz );
				float wd  = hydroDepth[ size_t( gz / 4u ) * hydroW + size_t( gx / 4u ) ];
				if ( wd > 0.14f ) {
					float sy = ( world.exactSurfY[ ci ] + wd * 0.5f ) / 256.0f;
					creatures.push_back( { glm::vec3( float( gx ) / float( worldMaps_t::DIM_XZ ) - 0.5f, sy,
									  float( gz ) / float( worldMaps_t::DIM_XZ ) - 0.5f ),
							       glm::vec3( 0.01f, 0.0f, 0.01f ), 2u, 0.85f, 0.0f, 2u, u01( rng ) * 6.28f } );
				}
			}
		}
	}

	void rebuildScentGrid() {
		std::fill( scentGrid.begin(), scentGrid.end(), 0.0f );
		for ( const auto& tb : tubers ) {
			if ( tb.harvested ) continue;
			int sx = std::clamp( int( ( tb.pos.x + 0.5f ) * float( SCENT_N ) ), 0, int( SCENT_N ) - 1 );
			int sz = std::clamp( int( ( tb.pos.z + 0.5f ) * float( SCENT_N ) ), 0, int( SCENT_N ) - 1 );
			for ( int dz = -3; dz <= 3; ++dz ) {
				for ( int dx = -3; dx <= 3; ++dx ) {
					int nx = sx + dx;
					int nz = sz + dz;
					if ( nx < 0 || nx >= int( SCENT_N ) || nz < 0 || nz >= int( SCENT_N ) ) continue;
					float d2 = float( dx * dx + dz * dz );
					scentGrid[ size_t( nz ) * SCENT_N + size_t( nx ) ] += tb.nutrition / ( 1.0f + d2 * 0.8f );
				}
			}
		}
	}
	bool stepCreatures( worldMaps_t& world, const std::vector< float >& hydroDepth, uint32_t hydroW, forestSystem_t& forest, float dtSec,
			    float simSpeed, uint32_t frameSeed ) {
		if ( simSpeed <= 0.0f ) return false;
		float dt	= std::min( dtSec, 0.05f ) * simSpeed;
		bool plantedNew = false;
		std::mt19937 rng( frameSeed ^ 0x71D3A49u );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );

		rebuildScentGrid();

		// Regrow occasional tubers beneath mature trees
		if ( tubers.size() < 75u && !forest.trees.empty() && u01( rng ) < dt * 0.6f ) {
			const auto& tr = forest.trees[ rng() % forest.trees.size() ];
			if ( tr.growthStage >= 6 ) {
				float ang = u01( rng ) * 6.28318f;
				float rad = 0.008f + u01( rng ) * 0.015f;
				tubers.push_back(
				    { glm::vec3( std::clamp( tr.basePos.x + std::cos( ang ) * rad, -0.46f, 0.46f ), tr.basePos.y - 0.004f,
						 std::clamp( tr.basePos.z + std::sin( ang ) * rad, -0.46f, 0.46f ) ),
				      0.8f, false } );
			}
		}

		for ( auto& cr : creatures ) {
			cr.phase += dt * ( cr.guild == 1u ? 18.0f : ( cr.guild == 2u ? 11.0f : 7.0f ) );

			if ( cr.guild == 0u ) {
				// DIGGER: Gradient ascent on subsurface tuber scent grid
				int sx = std::clamp( int( ( cr.pos.x + 0.5f ) * float( SCENT_N ) ), 1, int( SCENT_N ) - 2 );
				int sz = std::clamp( int( ( cr.pos.z + 0.5f ) * float( SCENT_N ) ), 1, int( SCENT_N ) - 2 );
				float gX =
				    scentGrid[ size_t( sz ) * SCENT_N + size_t( sx + 1 ) ] - scentGrid[ size_t( sz ) * SCENT_N + size_t( sx - 1 ) ];
				float gZ =
				    scentGrid[ size_t( sz + 1 ) * SCENT_N + size_t( sx ) ] - scentGrid[ size_t( sz - 1 ) * SCENT_N + size_t( sx ) ];
				glm::vec2 steer( gX, gZ );
				if ( glm::length( steer ) > 1e-4f )
					steer = glm::normalize( steer );
				else
					steer = glm::vec2( std::cos( cr.phase * 0.25f ), std::sin( cr.phase * 0.25f ) );

				cr.vel.x = glm::mix( cr.vel.x, steer.x * 0.022f, 0.12f );
				cr.vel.z = glm::mix( cr.vel.z, steer.y * 0.022f, 0.12f );
				cr.pos.x = std::clamp( cr.pos.x + cr.vel.x * dt, -0.47f, 0.47f );
				cr.pos.z = std::clamp( cr.pos.z + cr.vel.z * dt, -0.47f, 0.47f );

				uint32_t gx = uint32_t(
				    std::clamp( int( ( cr.pos.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
				uint32_t gz = uint32_t(
				    std::clamp( int( ( cr.pos.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
				cr.pos.y = world.exactSurfY[ world.idx( gx, gz ) ] / 256.0f;

				for ( auto& tb : tubers ) {
					if ( !tb.harvested &&
					     glm::distance( glm::vec2( cr.pos.x, cr.pos.z ), glm::vec2( tb.pos.x, tb.pos.z ) ) < 0.012f ) {
						tb.harvested	  = true;
						cr.seedPayload	  = 1.0f;
						cr.carriedSpecies = 0u;
						break;
					}
				}
				if ( cr.seedPayload > 0.0f && u01( rng ) < dt * 0.35f && forest.trees.size() < 165u ) {
					if ( forest.trySpawnTree( world, cr.pos.x + 0.5f, cr.pos.z + 0.5f, 0.22f, rng, true ) ) {
						for ( int fz = -6; fz <= 6; ++fz )
							for ( int fx = -6; fx <= 6; ++fx ) {
								size_t fi = world.idx(
								    uint32_t( std::clamp( int( gx ) + fx, 0, int( worldMaps_t::DIM_XZ ) - 1 ) ),
								    uint32_t( std::clamp( int( gz ) + fz, 0, int( worldMaps_t::DIM_XZ ) - 1 ) ) );
								world.soilFertility[ fi ] = std::min( 1.45f, world.soilFertility[ fi ] + 0.18f );
							}
						cr.seedPayload = 0.0f;
						plantedNew     = true;
					}
				}
			} else if ( cr.guild == 1u ) {
				// FLIER: Pollinate canopies, eat ripe berries, and disperse seeds across ridges
				glm::vec3 target =
				    cr.pos + glm::vec3( std::cos( cr.phase * 0.12f ) * 0.05f, 0.0f, std::sin( cr.phase * 0.12f ) * 0.05f );
				bool hasFruitTarget = false;
				for ( auto& fr : forest.fruits ) {
					if ( fr.eaten ) continue;
					float d = glm::distance( cr.pos, fr.pos );
					if ( d < 0.14f ) {
						target	       = fr.pos;
						hasFruitTarget = true;
						if ( d < 0.012f ) {
							fr.eaten	  = true;
							cr.seedPayload	  = 1.0f;
							cr.carriedSpecies = fr.species;
						}
						break;
					}
				}
				if ( !hasFruitTarget && !forest.trees.empty() ) {
					const auto& tr = forest.trees[ size_t( cr.phase * 3.0f ) % forest.trees.size() ];
					target	       = tr.basePos + glm::vec3( 0.0f, 0.0045f * float( tr.growthStage ), 0.0f );
					if ( glm::distance( cr.pos, target ) < 0.025f ) {
						const_cast< treeInstance_t& >( tr ).pollination = std::min( 1.0f, tr.pollination + dt * 0.4f );
					}
				}
				glm::vec3 desired = glm::normalize( target - cr.pos + glm::vec3( 1e-5f ) ) * 0.055f;
				cr.vel		  = glm::mix( cr.vel, desired, 0.08f );
				cr.pos += cr.vel * dt;
				cr.pos.x = std::clamp( cr.pos.x, -0.48f, 0.48f );
				cr.pos.z = std::clamp( cr.pos.z, -0.48f, 0.48f );
				cr.pos.y = std::clamp( cr.pos.y, 0.08f, 0.34f );

				if ( cr.seedPayload > 0.0f && u01( rng ) < dt * 0.45f && forest.trees.size() < 165u ) {
					if ( forest.trySpawnTree( world, cr.pos.x + 0.5f, cr.pos.z + 0.5f, 0.22f, rng, false ) ) {
						uint32_t pgx = uint32_t( std::clamp( int( ( cr.pos.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0,
										     int( worldMaps_t::DIM_XZ ) - 1 ) );
						uint32_t pgz = uint32_t( std::clamp( int( ( cr.pos.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0,
										     int( worldMaps_t::DIM_XZ ) - 1 ) );
						for ( int fz = -6; fz <= 6; ++fz )
							for ( int fx = -6; fx <= 6; ++fx ) {
								size_t fi = world.idx(
								    uint32_t( std::clamp( int( pgx ) + fx, 0, int( worldMaps_t::DIM_XZ ) - 1 ) ),
								    uint32_t( std::clamp( int( pgz ) + fz, 0, int( worldMaps_t::DIM_XZ ) - 1 ) ) );
								world.soilFertility[ fi ] = std::min( 1.45f, world.soilFertility[ fi ] + 0.18f );
							}
						cr.seedPayload = 0.0f;
						plantedNew     = true;
					}
				}
			} else {
				// SWIMMER: Swim along stream channel & graze riparian banks
				uint32_t gx = uint32_t(
				    std::clamp( int( ( cr.pos.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 2, int( worldMaps_t::DIM_XZ ) - 3 ) );
				uint32_t gz = uint32_t(
				    std::clamp( int( ( cr.pos.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 2, int( worldMaps_t::DIM_XZ ) - 3 ) );
				float bestD = -1.0f;
				glm::vec2 bestDir( std::cos( cr.phase * 0.2f ), std::sin( cr.phase * 0.2f ) );
				for ( int dz = -2; dz <= 2; ++dz ) {
					for ( int dx = -2; dx <= 2; ++dx ) {
						if ( dx == 0 && dz == 0 ) continue;
						float wd =
						    hydroDepth[ size_t( std::clamp( int( gz ) + dz, 0, int( worldMaps_t::DIM_XZ ) - 1 ) / 4 ) *
								    hydroW +
								size_t( std::clamp( int( gx ) + dx, 0, int( worldMaps_t::DIM_XZ ) - 1 ) / 4 ) ];
						if ( wd > bestD ) {
							bestD	= wd;
							bestDir = glm::normalize( glm::vec2( float( dx ), float( dz ) ) );
						}
					}
				}
				cr.vel.x  = glm::mix( cr.vel.x, bestDir.x * 0.026f, 0.14f );
				cr.vel.z  = glm::mix( cr.vel.z, bestDir.y * 0.026f, 0.14f );
				cr.pos.x  = std::clamp( cr.pos.x + cr.vel.x * dt, -0.47f, 0.47f );
				cr.pos.z  = std::clamp( cr.pos.z + cr.vel.z * dt, -0.47f, 0.47f );
				size_t ci = world.idx( gx, gz );
				float wd  = hydroDepth[ size_t( gz / 4u ) * hydroW + size_t( gx / 4u ) ];
				cr.pos.y  = ( world.exactSurfY[ ci ] + std::max( 0.05f, wd * 0.55f ) ) / 256.0f;
			}
		}

		tubers.erase( std::remove_if( tubers.begin(), tubers.end(), []( const rootTuber_t& t ) { return t.harvested; } ), tubers.end() );
		return plantedNew;
	}

	void buildCreatureMesh( bool hideGround, std::vector< meshVertex_t >& outVerts ) const {
		// Underground tubers (always visible in cutaway mode!)
		for ( const auto& tb : tubers ) {
			if ( tb.harvested ) continue;
			float r = 0.0020f;
			glm::vec3 col( 0.76f, 0.56f, 0.30f );
			glm::vec3 n( 0, 1, 0 );
			outVerts.push_back( { tb.pos + glm::vec3( -r, 0, -r ), n, col } );
			outVerts.push_back( { tb.pos + glm::vec3( r, 0, -r ), n, col * 0.90f } );
			outVerts.push_back( { tb.pos + glm::vec3( 0, r * 1.4f, r ), n, col * 1.12f } );
		}

		for ( const auto& cr : creatures ) {
			if ( hideGround && cr.guild != 0u ) continue;
			glm::vec3 fwd = ( glm::length( glm::vec2( cr.vel.x, cr.vel.z ) ) > 1e-5f )
					    ? glm::normalize( glm::vec3( cr.vel.x, 0.0f, cr.vel.z ) )
					    : glm::vec3( 1.0f, 0.0f, 0.0f );
			glm::vec3 side( -fwd.z, 0.0f, fwd.x );
			glm::vec3 up( 0.0f, 1.0f, 0.0f );

			if ( cr.guild == 0u ) {
				// Digger (warm russet-ochre badger/vole body)
				float len = 0.0055f, wid = 0.0028f;
				glm::vec3 col = cr.seedPayload > 0.0f ? glm::vec3( 0.85f, 0.58f, 0.24f ) : glm::vec3( 0.58f, 0.38f, 0.22f );
				outVerts.push_back( { cr.pos + fwd * len + up * 0.0015f, up, col * 1.1f } );
				outVerts.push_back( { cr.pos - fwd * len + side * wid + up * 0.0012f, up, col } );
				outVerts.push_back( { cr.pos - fwd * len - side * wid + up * 0.0012f, up, col * 0.9f } );
			} else if ( cr.guild == 1u ) {
				// Flier (bright azure/gold canopy bird with flapping wings)
				float flap    = std::sin( cr.phase ) * 0.0032f;
				float span    = 0.0065f;
				glm::vec3 col = cr.seedPayload > 0.0f ? glm::vec3( 0.98f, 0.68f, 0.18f ) : glm::vec3( 0.26f, 0.72f, 0.96f );
				outVerts.push_back( { cr.pos + fwd * 0.0045f, up, col * 1.15f } );
				outVerts.push_back( { cr.pos - fwd * 0.0030f, up, col * 0.85f } );
				outVerts.push_back( { cr.pos + side * span + up * flap, up, col } );

				outVerts.push_back( { cr.pos + fwd * 0.0045f, up, col * 1.15f } );
				outVerts.push_back( { cr.pos - side * span + up * flap, up, col } );
				outVerts.push_back( { cr.pos - fwd * 0.0030f, up, col * 0.85f } );
			} else {
				// Swimmer (iridescent teal/coral stream fish with tail wag)
				float wag = std::sin( cr.phase ) * 0.0022f;
				glm::vec3 col( 0.92f, 0.44f, 0.28f );
				outVerts.push_back( { cr.pos + fwd * 0.0052f, up, col * 1.15f } );
				outVerts.push_back( { cr.pos - fwd * 0.0020f + side * 0.0020f, up, col } );
				outVerts.push_back( { cr.pos - fwd * 0.0020f - side * 0.0020f, up, col * 0.9f } );

				outVerts.push_back( { cr.pos - fwd * 0.0020f, up, col * 0.9f } );
				outVerts.push_back( { cr.pos - fwd * 0.0065f + side * ( 0.0022f + wag ), up, col * 1.1f } );
				outVerts.push_back( { cr.pos - fwd * 0.0065f + side * ( -0.0022f + wag ), up, col * 0.85f } );
			}
		}
	}
};

#endif
