#ifndef HYDROLOGY_H
#define HYDROLOGY_H

#include "sphereRenderer.h"
#include "worldGen.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

struct foamParticle_t {
	glm::vec2 pos, vel;
	float life, maxLife, radius, sizeScale;
};

struct hydrologySim_t {
	static constexpr uint32_t GRID_W = worldMaps_t::DIM_XZ / 4u;
	static constexpr uint32_t GRID_H = worldMaps_t::DIM_XZ / 4u;

	uint32_t springX = GRID_W / 2u;
	uint32_t springZ = GRID_H / 2u;

	std::vector< float > depth, sediment;
	std::vector< glm::vec3 > baseGroundColor;
	std::vector< uint8_t > wetPainted;
	std::vector< glm::vec4 > flux;
	std::vector< glm::vec2 > vel;
	std::vector< foamParticle_t > foam;

	void init( worldMaps_t& world ) {
		const size_t n = size_t( GRID_W ) * GRID_H;
		depth.assign( n, 0.0f );
		sediment.assign( n, 0.0f );
		flux.assign( n, glm::vec4( 0.0f ) );
		vel.assign( n, glm::vec2( 0.0f ) );
		foam.clear();
		baseGroundColor = world.surfColor;
		wetPainted.assign( size_t( worldMaps_t::DIM_XZ ) * worldMaps_t::DIM_XZ, 0u );

		for ( const auto& rk : world.rockHulls ) {
			if ( rk.halfExtents.x < 0.018f && rk.halfExtents.z < 0.018f ) continue;
			int cx	= int( ( rk.center.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) );
			int cz	= int( ( rk.center.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) );
			int rad = int( std::max( rk.halfExtents.x, rk.halfExtents.z ) * float( worldMaps_t::DIM_XZ ) * 1.45f ) + 4;
			for ( int dz = -rad; dz <= rad; ++dz ) {
				for ( int dx = -rad; dx <= rad; ++dx ) {
					int px = cx + dx, pz = cz + dz;
					if ( px < 1 || pz < 1 || px >= int( worldMaps_t::DIM_XZ ) - 1 || pz >= int( worldMaps_t::DIM_XZ ) - 1 )
						continue;
					float dist = std::hypot( float( dx ), float( dz ) ) / float( rad );
					size_t i   = world.idx( uint32_t( px ), uint32_t( pz ) );
					if ( dist < 0.68f )
						world.aquiferHead[ i ] = world.bedrockY[ i ];
					else if ( dist < 1.0f )
						world.aquiferHead[ i ] =
						    std::min( world.exactSurfY[ i ] - 0.3f, world.aquiferHead[ i ] + 2.6f * ( 1.0f - dist ) );
				}
			}
		}

		float bestH = -1.0f;
		for ( uint32_t z = 18; z < GRID_H - 18; ++z ) {
			for ( uint32_t x = 18; x < GRID_W - 18; ++x ) {
				float elev = world.exactSurfY[ world.idx( x * 4u + 2u, z * 4u + 2u ) ];
				if ( elev > bestH ) {
					bestH	= elev;
					springX = x;
					springZ = z;
				}
			}
		}
	}

	void pourAtWorldPos( worldMaps_t& world, glm::vec3 wp, float dt ) {
		int gx	   = std::clamp( int( ( wp.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 2, int( worldMaps_t::DIM_XZ ) - 3 );
		int gz	   = std::clamp( int( ( wp.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 2, int( worldMaps_t::DIM_XZ ) - 3 );
		size_t pci = size_t( gz / 4 ) * GRID_W + size_t( gx / 4 );
		for ( int oz = -1; oz <= 1; ++oz )
			for ( int ox = -1; ox <= 1; ++ox ) {
				size_t nci = size_t( std::clamp( int( gz / 4 ) + oz, 1, int( GRID_H ) - 2 ) ) * GRID_W +
					     size_t( std::clamp( int( gx / 4 ) + ox, 1, int( GRID_W ) - 2 ) );
				float w	     = ( ox == 0 && oz == 0 ) ? 1.0f : 0.45f;
				depth[ nci ] = std::min( 4.5f, depth[ nci ] + dt * 14.0f * w );
				sediment[ nci ] += dt * 0.35f * w;
			}
		if ( foam.size() < 2600u ) {
			float a = float( foam.size() * 97u ) * 0.23f;
			foam.push_back( { glm::vec2( float( gx ) + std::cos( a ) * 3.0f, float( gz ) + std::sin( a ) * 3.0f ),
					  glm::vec2( std::cos( a ) * 4.0f, std::sin( a ) * 4.0f ), 1.3f, 1.3f, 0.0022f,
					  0.45f + 1.45f * std::fmod( float( foam.size() ) * 0.618f, 1.0f ) } );
		}

		for ( int dz = -10; dz <= 10; ++dz ) {
			int pz = gz + dz;
			if ( pz < 2 || pz >= int( worldMaps_t::DIM_XZ ) - 2 ) continue;
			for ( int dx = -10; dx <= 10; ++dx ) {
				int px = gx + dx;
				if ( px < 2 || px >= int( worldMaps_t::DIM_XZ ) - 2 ) continue;
				if ( std::hypot( float( dx ), float( dz ) ) <= 10.0f ) {
					size_t wi	      = world.idx( uint32_t( px ), uint32_t( pz ) );
					world.soilMoist[ wi ] = 254u;
					if ( world.soilMat[ wi ] == 3u )
						world.surfColor[ wi ] = glm::mix( world.surfColor[ wi ], glm::vec3( 0.10f, 0.32f, 0.13f ), 0.35f );
				}
			}
		}
	}
	bool step( worldMaps_t& world, float dtSec, float rainRate, float erosionScale ) {
		const float dt		       = ( dtSec < 0.025f ) ? dtSec : 0.025f;
		bool terrainMod		       = false;
		float* __restrict pDepth       = depth.data();
		float* __restrict pSed	       = sediment.data();
		glm::vec4* __restrict pFlux    = flux.data();
		glm::vec2* __restrict pVel     = vel.data();
		float* __restrict pSurfY       = world.exactSurfY.data();
		const float* __restrict pBedRO = world.bedrockY.data();
		float* __restrict pAquifer     = world.aquiferHead.data();
		uint8_t* __restrict pMoist     = world.soilMoist.data();
		glm::vec3* __restrict pColor   = world.surfColor.data();
		constexpr uint32_t W_XZ	       = worldMaps_t::DIM_XZ;

		const float alpha = ( dt * 3.5f < 0.22f ) ? ( dt * 3.5f ) : 0.22f;
		for ( uint32_t z = 1; z < GRID_H - 1; ++z ) {
			const size_t fiRow = size_t( z * 4u + 2u ) * W_XZ + 2u;
			for ( uint32_t x = 1; x < GRID_W - 1; ++x ) {
				const size_t i	= fiRow + size_t( x * 4u );
				const float bed = pBedRO[ i ];
				const float h	= pAquifer[ i ];
				if ( h <= bed + 0.02f ) continue;

				const float avg =
				    0.25f * ( pAquifer[ i - 4u ] + pAquifer[ i + 4u ] + pAquifer[ i - 4u * W_XZ ] + pAquifer[ i + 4u * W_XZ ] );
				float nextH = h + ( avg - h ) * alpha;
				if ( nextH < bed ) nextH = bed;
				const float surf = pSurfY[ i ];

				if ( nextH >= surf - 0.15f ) {
					pMoist[ i ] = 254u;
					nextH	    = surf - 0.15f;
				} else if ( nextH > surf - 2.2f ) {
					const int nm = int( pMoist[ i ] ) + 2;
					pMoist[ i ]  = uint8_t( nm > 250 ? 250 : nm );
				}
				pAquifer[ i ] = nextH;
			}
		}

		for ( int dz = -2; dz <= 2; ++dz ) {
			for ( int dx = -2; dx <= 2; ++dx ) {
				const uint32_t sx = uint32_t( std::clamp( int( springX ) + dx, 2, int( GRID_W ) - 3 ) );
				const uint32_t sz = uint32_t( std::clamp( int( springZ ) + dz, 2, int( GRID_H ) - 3 ) );
				const float dist  = std::hypot( float( dx ), float( dz ) );
				if ( dist > 2.2f ) continue;

				const size_t sci = size_t( sz ) * GRID_W + sx;
				const float gain = 1.0f - dist * 0.35f;
				pDepth[ sci ]	 = std::min( 3.6f, pDepth[ sci ] + dt * 6.0f * ( gain > 0.25f ? gain : 0.25f ) );

				const glm::vec3 sc = ( dist < 1.1f ) ? glm::vec3( 0.45f, 0.85f, 0.96f ) : glm::vec3( 0.16f, 0.60f, 0.83f );
				const size_t bFine = size_t( sz * 4u ) * W_XZ + size_t( sx * 4u );
				for ( uint32_t pz = 0; pz < 4u; ++pz )
					for ( uint32_t px = 0; px < 4u; ++px )
						pColor[ bFine + size_t( pz ) * W_XZ + px ] = sc;
				if ( foam.size() < 2400u ) {
					const float ang = float( foam.size() * 137u ) * 0.17f + pDepth[ sci ] * 23.0f;
					foam.push_back( { glm::vec2( float( sx ) * 4.0f + 2.0f + std::cos( ang ) * 2.2f,
								     float( sz ) * 4.0f + 2.0f + std::sin( ang ) * 2.2f ),
							  glm::vec2( std::cos( ang ) * 3.4f, std::sin( ang ) * 3.4f ), 1.45f, 1.45f, 0.0020f,
							  0.45f + 1.45f * std::fmod( float( foam.size() ) * 0.618f, 1.0f ) } );
				}
			}
		}

		const float accel = dt * 44.0f;
		const float evap  = dt * 0.022f;
		const float rAdd  = dt * rainRate * 0.45f;
		for ( uint32_t z = 1; z < GRID_H - 1; ++z ) {
			const size_t row     = size_t( z ) * GRID_W;
			const size_t fineRow = size_t( z * 4u + 2u ) * W_XZ + 2u;
			for ( uint32_t x = 1; x < GRID_W - 1; ++x ) {
				const size_t ci	 = row + x;
				const size_t fi	 = fineRow + size_t( x * 4u );
				const float surf = pSurfY[ fi ];
				float d		 = pDepth[ ci ];
				if ( surf < 16.3f && d < ( 16.3f - surf ) ) {
					d += ( 16.3f - surf ) * 0.25f;
					if ( d > 2.2f ) d = 2.2f;
				}
				if ( pAquifer[ fi ] >= surf - 0.15f ) {
					d += dt * 0.45f;
					if ( d > 2.4f ) d = 2.4f;
				}
				d += ( ( ( x * 37u + z * 91u ) & 7u ) == 0u ) ? rAdd : 0.0f;
				d	     = ( d > evap ) ? ( d - evap ) : 0.0f;
				pDepth[ ci ] = d;

				if ( d <= 1e-4f ) {
					pFlux[ ci ] = glm::vec4( 0.0f );
					continue;
				}
				const float hC	    = surf + d;
				const glm::vec4 old = pFlux[ ci ];
				float fx	    = old.x * 0.95f + accel * ( hC - ( pSurfY[ fi - 4u ] + pDepth[ ci - 1 ] ) );
				float fy	    = old.y * 0.95f + accel * ( hC - ( pSurfY[ fi + 4u ] + pDepth[ ci + 1 ] ) );
				float fz	    = old.z * 0.95f + accel * ( hC - ( pSurfY[ fi - 4u * W_XZ ] + pDepth[ ci - GRID_W ] ) );
				float fw	    = old.w * 0.95f + accel * ( hC - ( pSurfY[ fi + 4u * W_XZ ] + pDepth[ ci + GRID_W ] ) );
				if ( fx < 0.0f ) fx = 0.0f;
				if ( fy < 0.0f ) fy = 0.0f;
				if ( fz < 0.0f ) fz = 0.0f;
				if ( fw < 0.0f ) fw = 0.0f;
				const float sumF = ( fx + fy + fz + fw ) * dt;
				if ( sumF > d ) {
					const float s = d / sumF;
					fx *= s;
					fy *= s;
					fz *= s;
					fw *= s;
				}
				pFlux[ ci ] = glm::vec4( fx, fy, fz, fw );
			}
		}

		for ( uint32_t z = 1; z < GRID_H - 1; ++z ) {
			const size_t row = size_t( z ) * GRID_W;
			for ( uint32_t x = 1; x < GRID_W - 1; ++x ) {
				const size_t ci	   = row + x;
				const glm::vec4 fC = pFlux[ ci ];
				const float fLy = pFlux[ ci - 1 ].y, fRx = pFlux[ ci + 1 ].x;
				const float fDw = pFlux[ ci - GRID_W ].w, fUz = pFlux[ ci + GRID_W ].z;
				float dNew = pDepth[ ci ] + dt * ( fLy + fRx + fDw + fUz - fC.x - fC.y - fC.z - fC.w );
				if ( dNew < 0.0f ) dNew = 0.0f;
				pDepth[ ci ] = dNew;

				if ( dNew <= 1e-5f && pSed[ ci ] <= 1e-5f ) {
					pVel[ ci ] = glm::vec2( 0.0f );
					continue;
				}
				const float vx	  = 0.5f * ( fLy - fC.x + fC.y - fRx );
				const float vy	  = 0.5f * ( fDw - fC.z + fC.w - fUz );
				pVel[ ci ]	  = glm::vec2( vx, vy );
				const float spdSq = vx * vx + vy * vy;
				const float spd	  = ( spdSq > 1e-8f ) ? std::sqrt( spdSq ) : 0.0f;
				const float cap =
				    ( dNew > 0.045f && spd > 0.18f ) ? ( 0.045f * spd * ( dNew < 1.0f ? dNew : 1.0f ) * erosionScale ) : 0.0f;
				const float sed = pSed[ ci ];
				float dB   = std::clamp( ( cap > sed ) ? -dt * 0.05f * ( cap - sed ) : dt * 0.04f * ( sed - cap ), -0.012f, 0.012f );
				pSed[ ci ] = ( sed > dB ) ? ( sed - dB ) : 0.0f;

				const size_t baseFine = size_t( z * 4u ) * W_XZ + size_t( x * 4u );
				if ( world.soilMat[ baseFine + 2u * W_XZ + 2u ] != 4u ) {
					if ( dNew > 0.032f ) {
						const float wb	   = std::clamp( ( dNew - 0.032f ) * 4.5f, 0.25f, 1.0f );
						const glm::vec3 wc = ( dNew > 0.28f )	? glm::vec3( 0.08f, 0.34f, 0.66f )
								     : ( dNew > 0.10f ) ? glm::vec3( 0.14f, 0.52f, 0.82f )
											: glm::vec3( 0.28f, 0.72f, 0.92f );
						for ( uint32_t dz = 0; dz < 4u; ++dz )
							for ( uint32_t dx = 0; dx < 4u; ++dx ) {
								size_t k	= baseFine + size_t( dz ) * W_XZ + dx;
								pColor[ k ]	= glm::mix( baseGroundColor[ k ] * 0.72f, wc, wb );
								pMoist[ k ]	= 255u;
								wetPainted[ k ] = 1u;
							}
						terrainMod = true;
					} else if ( wetPainted[ baseFine ] ) {
						for ( uint32_t dz = 0; dz < 4u; ++dz )
							for ( uint32_t dx = 0; dx < 4u; ++dx ) {
								size_t k	= baseFine + size_t( dz ) * W_XZ + dx;
								pColor[ k ]	= baseGroundColor[ k ] * 0.76f;
								wetPainted[ k ] = 0u;
							}
						terrainMod = true;
					}
				}
				if ( dNew > 0.035f && std::abs( dB ) > 1.5e-4f ) {
					for ( uint32_t dz = 0; dz < 4u; ++dz )
						for ( uint32_t dx = 0; dx < 4u; ++dx ) {
							size_t k    = baseFine + size_t( dz ) * W_XZ + dx;
							pSurfY[ k ] = std::max( 14.0f, pSurfY[ k ] + dB );
						}
					terrainMod = true;
				}
				if ( spd > 0.24f && dNew > 0.04f && foam.size() < 2600u &&
				     ( ( x * 73u + z * 151u + uint32_t( dNew * 997.0f ) ) % 17u == 0u ) ) {
					float ml = 1.1f + 0.6f * std::min( 1.0f, spd );
					foam.push_back( { glm::vec2( float( x ) * 4.0f + 2.0f, float( z ) * 4.0f + 2.0f ),
							  glm::vec2( vx * 18.0f, vy * 18.0f ), ml, ml, 0.0014f + 0.0010f * std::min( 1.0f, spd ),
							  0.45f + 1.45f * std::fmod( float( foam.size() ) * 0.618f, 1.0f ) } );
				}
			}
		}
		return terrainMod;
	}

	void emitFoamSpheres( const worldMaps_t& world, const glm::mat4& viewProj, glm::vec3 camEye, float aspect, float dtSec, bool simActive,
			      std::vector< spherePoint_t >& outSpheres ) {
		outSpheres.clear();
		size_t write	    = 0;
		const float invEdge = 1.0f / float( worldMaps_t::DIM_XZ - 2u );
		for ( size_t i = 0; i < foam.size(); ++i ) {
			auto& fp  = foam[ i ];
			int cx	  = std::clamp( int( fp.pos.x * 0.25f ), 1, int( GRID_W ) - 2 );
			int cz	  = std::clamp( int( fp.pos.y * 0.25f ), 1, int( GRID_H ) - 2 );
			size_t ci = size_t( cz ) * GRID_W + size_t( cx );
			if ( simActive ) {
				// Combine virtual-pipe velocity with gentle downstream channel current & swirl
				float swirl	  = float( ( i * 37u ) & 15u ) * 0.42f + fp.life * 5.0f;
				glm::vec2 current = vel[ ci ] * 48.0f + glm::vec2( std::cos( swirl ) * 3.5f, 7.5f + std::sin( swirl ) * 3.5f );
				fp.vel		  = glm::mix( fp.vel, current, std::min( 1.0f, dtSec * 6.0f ) );
				fp.pos += fp.vel * dtSec;
				fp.life -= dtSec * 0.48f;
			}
			if ( fp.life <= 0.0f || fp.pos.x < 2.0f || fp.pos.x >= float( worldMaps_t::DIM_XZ - 3u ) || fp.pos.y < 2.0f ||
			     fp.pos.y >= float( worldMaps_t::DIM_XZ - 3u ) || depth[ ci ] < 0.015f )
				continue;

			uint32_t gx = uint32_t( fp.pos.x );
			uint32_t gz = uint32_t( fp.pos.y );
			float h	    = ( world.exactSurfY[ world.idx( gx, gz ) ] + depth[ ci ] * 0.65f ) / 256.0f;
			glm::vec3 wp( fp.pos.x * invEdge - 0.5f, h + 0.0014f, fp.pos.y * invEdge - 0.5f );

			glm::vec4 clip = viewProj * glm::vec4( wp, 1.0f );
			if ( clip.w > 0.05f ) {
				float ndcX = clip.x / clip.w;
				float ndcY = clip.y / clip.w;
				if ( ndcX >= -1.02f && ndcX <= 1.02f && ndcY >= -1.02f && ndcY <= 1.02f ) {
					// spZ = 0.0 -> spherePoint.vert uses s = 1/1.35 and d = 0.50 (in front of terrain, exact 1:1 NDC!)
					float life01 = std::clamp( fp.life / std::max( 0.1f, fp.maxLife ), 0.0f, 1.0f );
					float rad    = fp.radius * fp.sizeScale * ( 0.65f + 0.55f * life01 ) * ( 1.85f / clip.w );
					float alpha  = std::clamp( std::sin( life01 * 3.14159f ) * 1.15f, 0.16f, 0.96f );
					glm::vec3 c  = glm::mix( glm::vec3( 1.15f, 1.65f, 1.95f ), glm::vec3( 2.15f, 2.25f, 2.35f ), life01 );
					outSpheres.push_back( { glm::vec4( ndcX * aspect * 1.35f, ndcY * 1.35f,
									   std::clamp( 1.0f - ( clip.z / clip.w ) + 0.0008f, 0.002f, 0.998f ), rad ),
								glm::vec4( c, alpha ) } );
				}
			}
			foam[ write++ ] = fp;
		}
		foam.resize( write );
	}
};

#endif