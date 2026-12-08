// =============================================================================
// worldGen.h - Terrain Maps, Subsurface Aquifers & Craggy Rock Hulls
// =============================================================================
#ifndef WORLDGEN_H
#define WORLDGEN_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <vector>

struct meshVertex_t {
	glm::vec3 pos;
	glm::vec3 normal;
	glm::vec3 color;
	float windWeight = 0.0f;
};

struct rockHull_t {
	glm::vec3 center;
	glm::vec3 halfExtents;
	std::vector< glm::vec4 > planes;
	glm::vec3 color;
};

struct worldMaps_t {
	static constexpr uint32_t DIM_XZ = 768;
	static constexpr uint32_t DIM_Y	 = 128;

	std::vector< float > exactSurfY;
	std::vector< float > bedrockY;
	std::vector< float > aquiferHead;
	std::vector< uint8_t > soilMat;
	std::vector< uint8_t > soilMoist;
	std::vector< float > soilFertility;
	std::vector< glm::vec3 > surfColor;
	std::vector< rockHull_t > rockHulls;
	std::vector< meshVertex_t > cachedRockVerts;
	std::vector< float > cachedValleyAO;

	size_t idx( uint32_t x, uint32_t z ) const { return size_t( z ) * DIM_XZ + x; }

	void generate( uint32_t seed ) {
		const size_t count = size_t( DIM_XZ ) * DIM_XZ;
		exactSurfY.assign( count, 16.5f );
		bedrockY.assign( count, 4.0f );
		aquiferHead.assign( count, 10.0f );
		soilMat.assign( count, 3u );
		soilMoist.assign( count, 140u );
		soilFertility.assign( count, 0.65f );
		surfColor.assign( count, glm::vec3( 0.22f, 0.42f, 0.16f ) );
		rockHulls.clear();

		const int N = 1025;
		std::vector< float > h( size_t( N ) * N, 0.0f );
		std::mt19937 rng( seed );
		auto randAmp = [ & ]( float amp ) { return std::uniform_real_distribution< float >( -amp, amp )( rng ); };

		h[ 0 ]			   = 0.45f;
		h[ N - 1 ]		   = 0.65f;
		h[ ( N - 1 ) * N ]	   = 0.50f;
		h[ ( N - 1 ) * N + N - 1 ] = 0.35f;
		float amp		   = 0.55f;
		for ( int step = N - 1; step > 1; step /= 2 ) {
			int half = step / 2;
			for ( int z = half; z < N - 1; z += step ) {
				for ( int x = half; x < N - 1; x += step ) {
					float avg      = 0.25f * ( h[ ( z - half ) * N + x - half ] + h[ ( z - half ) * N + x + half ] +
								   h[ ( z + half ) * N + x - half ] + h[ ( z + half ) * N + x + half ] );
					h[ z * N + x ] = avg + randAmp( amp );
				}
			}
			for ( int z = 0; z < N; z += half ) {
				for ( int x = ( z + half ) % step; x < N; x += step ) {
					float sum = 0.0f;
					int cnt	  = 0;
					if ( x >= half ) {
						sum += h[ z * N + x - half ];
						cnt++;
					}
					if ( x + half < N ) {
						sum += h[ z * N + x + half ];
						cnt++;
					}
					if ( z >= half ) {
						sum += h[ ( z - half ) * N + x ];
						cnt++;
					}
					if ( z + half < N ) {
						sum += h[ ( z + half ) * N + x ];
						cnt++;
					}
					h[ z * N + x ] = ( sum / float( cnt ) ) + randAmp( amp );
				}
			}
			amp *= 0.58f;
		}

		float minH = 1e9f, maxH = -1e9f;
		for ( float v : h ) {
			minH = std::min( minH, v );
			maxH = std::max( maxH, v );
		}
		const float span       = std::max( 0.001f, maxH - minH );
		const float s1	       = std::sin( float( seed ) * 1.37f );
		const float s2	       = std::cos( float( seed ) * 2.19f );
		const float s3	       = std::sin( float( seed ) * 3.71f );
		const float waterLevel = 16.5f;

		for ( uint32_t z = 0; z < DIM_XZ; ++z ) {
			for ( uint32_t x = 0; x < DIM_XZ; ++x ) {
				float norm = ( h[ size_t( z ) * N + x ] - minH ) / span;
				float wx   = float( x ) / float( DIM_XZ ) - 0.5f;
				float wz   = float( z ) / float( DIM_XZ ) - 0.5f;

				float hillA =
				    std::exp( -( ( wx + 0.22f * s2 ) * ( wx + 0.22f * s2 ) + ( wz + 0.22f * s1 ) * ( wz + 0.22f * s1 ) ) / 0.036f ) *
				    ( 24.0f + 8.0f * std::abs( s1 ) );
				float hillB =
				    std::exp( -( ( wx - 0.25f * s1 ) * ( wx - 0.25f * s1 ) + ( wz + 0.20f * s3 ) * ( wz + 0.20f * s3 ) ) / 0.044f ) *
				    ( 22.0f + 8.0f * std::abs( s2 ) );
				float hillC =
				    std::exp( -( ( wx + 0.21f * s3 ) * ( wx + 0.21f * s3 ) + ( wz - 0.24f * s2 ) * ( wz - 0.24f * s2 ) ) / 0.040f ) *
				    ( 24.0f + 7.0f * std::abs( s3 ) );
				float ridge = ( 0.5f + 0.5f * std::sin( wx * ( 7.0f + 3.0f * std::abs( s1 ) ) + s2 * 3.14f ) *
							   std::cos( wz * ( 6.5f + 3.0f * std::abs( s2 ) ) - s3 * 3.14f ) ) *
					      15.0f;

				float hollowA =
				    std::exp( -( ( wx - 0.08f * s3 ) * ( wx - 0.08f * s3 ) + ( wz + 0.08f * s2 ) * ( wz + 0.08f * s2 ) ) / 0.025f ) *
				    ( 15.5f + 5.0f * std::abs( s2 ) );
				float hollowB =
				    std::exp( -( ( wx - 0.18f * s2 ) * ( wx - 0.18f * s2 ) + ( wz - 0.18f * s1 ) * ( wz - 0.18f * s1 ) ) / 0.028f ) *
				    ( 17.0f + 5.0f * std::abs( s3 ) );

				float pondBasin = 0.0f;
				for ( int p = 0; p < 7; ++p ) {
					float px = std::sin( float( seed ) * 0.73f + float( p ) * 2.39996f ) * 0.34f;
					float pz = std::cos( float( seed ) * 1.19f + float( p ) * 2.39996f ) * 0.34f;
					pondBasin +=
					    std::exp( -( ( wx - px ) * ( wx - px ) + ( wz - pz ) * ( wz - pz ) ) / ( p < 2 ? 0.0042f : 0.0018f ) ) *
					    ( p < 2 ? 16.5f : 13.5f );
				}

				float streamFreq     = 7.5f + 3.5f * std::abs( s2 );
				float streamCurve    = ( 0.10f + 0.07f * std::abs( s1 ) ) * std::sin( wz * streamFreq + s3 * 3.14f );
				float bendCurvature  = -std::sin( wz * streamFreq + s3 * 3.14f );
				float signedStream   = wx - streamCurve;
				float absStream	     = std::abs( signedStream );
				float bankSide	     = ( signedStream * bendCurvature > 0.0f ) ? 1.0f : 0.0f;
				float bankSteepness  = glm::mix( 0.065f, 0.022f, bankSide );
				float channelProfile = glm::smoothstep( 0.036f, 0.036f + bankSteepness, absStream );
				float embankmentCrest =
				    std::exp( -std::pow( ( absStream - ( 0.020f + bankSteepness ) ) / 0.022f, 2.0f ) ) * ( 3.5f + 5.0f * bankSide );

				float fbmDetail = 0.0f;
				float fFreq = 10.5f, fAmp = 2.8f;
				float dwX = wx + 0.035f * std::sin( wz * 9.0f + s2 * 2.0f );
				float dwZ = wz + 0.035f * std::cos( wx * 8.5f - s1 * 2.0f );
				for ( int oct = 0; oct < 5; ++oct ) {
					float ang = float( oct ) * 2.399963f + s1 * 1.7f;
					float ca = std::cos( ang ), sa = std::sin( ang );
					float rx = dwX * ca - dwZ * sa, rz = dwX * sa + dwZ * ca;
					float ph = float( oct ) * 1.91f + s3 * 2.1f;
					float wv = std::sin( rx * fFreq + ph ) * std::cos( rz * ( fFreq * 1.04f ) - ph * 0.8f );
					float rg = 1.0f - std::abs( std::sin( rx * ( fFreq * 0.82f ) + s2 * float( oct + 1 ) ) );
					fbmDetail += ( wv * 0.68f + ( rg - 0.5f ) * 0.45f ) * fAmp;
					fFreq *= 2.08f;
					fAmp *= 0.48f;
				}
				float baseElev = 22.0f + hillA + hillB + hillC + ridge - hollowA - hollowB - pondBasin + ( norm - 0.5f ) * 8.5f +
						 fbmDetail + embankmentCrest;
				float hFloat = glm::mix( 14.5f, baseElev, channelProfile * ( 1.0f - hollowB / 20.0f ) );

				bool isWater	 = ( hFloat < waterLevel );
				float finalH	 = isWater ? waterLevel : std::min( hFloat, float( DIM_Y - 16u ) );
				size_t ci	 = idx( x, z );
				exactSurfY[ ci ] = finalH;

				float inHollow	= std::clamp( 1.0f - ( finalH - waterLevel ) / 14.0f, 0.0f, 1.0f );
				float highRidge = std::clamp( ( finalH - 30.0f ) / 18.0f, 0.0f, 1.0f );
				soilMoist[ ci ] = isWater ? 255u : uint8_t( std::clamp( ( 0.52f + inHollow * 0.46f ) * 255.0f, 130.0f, 252.0f ) );
				float fertPatch = 0.5f + 0.30f * std::sin( wx * 11.0f + s1 * 2.5f ) * std::cos( wz * 10.5f - s2 * 2.5f ) +
						  0.20f * std::cos( ( wx - wz ) * 23.0f + s3 );
				soilFertility[ ci ] =
				    isWater ? 1.0f : std::clamp( 0.35f + inHollow * 0.38f - highRidge * 0.22f + fertPatch * 0.45f, 0.18f, 1.35f );

				bool isCutbank	= ( !isWater && bankSide > 0.5f && absStream >= 0.018f && absStream < 0.052f );
				bool isPointBar = ( !isWater && finalH < waterLevel + 1.45f );

				if ( isWater ) {
					soilMat[ ci ]	= 4u;
					float depth	= std::clamp( ( waterLevel - hFloat ) * 4.5f, 0.0f, 18.0f );
					surfColor[ ci ] = glm::vec3( 32.0f - depth * 0.4f, 116.0f - depth, 178.0f - depth ) / 255.0f;
				} else if ( isCutbank ) {
					soilMat[ ci ] = 2u;
					surfColor[ ci ] =
					    glm::vec3( 112.0f + ( rng() % 14 ), 76.0f + ( rng() % 12 ), 46.0f + ( rng() % 10 ) ) / 255.0f;
				} else if ( isPointBar ) {
					soilMat[ ci ] = 2u;
					surfColor[ ci ] =
					    glm::vec3( 136.0f + ( rng() % 14 ), 122.0f + ( rng() % 12 ), 86.0f + ( rng() % 10 ) ) / 255.0f;
				} else {
					soilMat[ ci ] = 3u;
					float fert01  = std::clamp( ( soilFertility[ ci ] - 0.20f ) / 1.10f, 0.0f, 1.0f );
					float moist01 = float( soilMoist[ ci ] ) / 255.0f;
					glm::vec3 dryPoor( 0.24f, 0.29f, 0.09f );   // Dry ridge olive-sage
					glm::vec3 richFert( 0.07f, 0.34f, 0.10f );  // High-fertility deep meadow green
					glm::vec3 dampHumus( 0.06f, 0.22f, 0.09f ); // Saturated riparian/aquifer loam
					glm::vec3 grassCol = glm::mix( dryPoor, richFert, fert01 );
					grassCol	   = glm::mix( grassCol, dampHumus, std::clamp( ( moist01 - 0.58f ) * 1.85f, 0.0f, 0.75f ) );
					float grain	   = 0.94f + 0.12f * ( float( rng() % 100u ) / 100.0f );
					surfColor[ ci ]	   = grassCol * grain;
				}

				float basin = 3.5f + 2.2f * std::sin( wx * 9.0f + float( seed ) * 0.17f ) * std::cos( wz * 8.5f ) +
					      1.4f * std::cos( ( wx + wz ) * 15.0f );
				bedrockY[ ci ]	  = std::clamp( basin, 1.5f, std::max( 2.0f, finalH - 4.5f ) );
				float table	  = bedrockY[ ci ] + 4.8f + 2.4f * std::cos( wx * 11.0f - wz * 10.0f );
				aquiferHead[ ci ] = std::min( finalH - 0.8f, std::max( bedrockY[ ci ] + 0.5f, table ) );
			}
		}
		generateCraggyRocks( seed );
	}
	void generateCraggyRocks( uint32_t seed ) {
		std::mt19937 rng( seed ^ 0x77B1C3D9u );
		std::uniform_real_distribution< float > u01( 0.0f, 1.0f );
		const std::array< glm::vec3, 6 > axes{ { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } } };

		std::vector< glm::vec2 > clusters( 36 );
		for ( int c = 0; c < 36; ++c )
			clusters[ c ] = glm::vec2( 0.08f + u01( rng ) * 0.84f, 0.08f + u01( rng ) * 0.84f );

		for ( int i = 0; i < 360; ++i ) {
			int cid	      = i % 36;
			bool isGiant  = ( i < 3 );
			bool isAnchor = ( i >= 3 && i < 39 );
			float spread  = isAnchor ? 0.004f : ( 0.014f + u01( rng ) * 0.042f );
			float ang     = u01( rng ) * 6.28318f;
			float fx      = std::clamp( clusters[ cid ].x + std::cos( ang ) * spread, 0.04f, 0.96f );
			float fz      = std::clamp( clusters[ cid ].y + std::sin( ang ) * spread, 0.04f, 0.96f );
			uint32_t gx   = std::min( DIM_XZ - 1u, uint32_t( fx * float( DIM_XZ ) ) );
			uint32_t gz   = std::min( DIM_XZ - 1u, uint32_t( fz * float( DIM_XZ ) ) );
			float groundY = exactSurfY[ idx( gx, gz ) ] / 256.0f;

			int shapeType = i % 3;
			float cScale  = isGiant ? ( 2.4f + u01( rng ) * 0.7f ) : isAnchor ? 1.25f : ( 0.38f + u01( rng ) * 0.75f );
			glm::vec3 ext( ( 0.009f + u01( rng ) * 0.013f ) * cScale, ( 0.007f + u01( rng ) * 0.012f ) * cScale,
				       ( 0.008f + u01( rng ) * 0.013f ) * cScale );
			if ( shapeType == 1 ) {
				ext.x *= 1.55f;
				ext.y *= 0.65f;
			} else if ( shapeType == 2 ) {
				ext.x *= 0.60f;
				ext.y *= 1.65f;
			}

			float dMode = u01( rng );
			float wy    = isGiant		  ? std::max( ext.y + 0.003f, groundY - ext.y * 0.85f )
				      : ( dMode < 0.32f ) ? ( groundY + ext.y * ( 0.10f + u01( rng ) * 0.30f ) )
							  : std::max( ext.y + 0.003f, groundY - ext.y * ( 0.8f + u01( rng ) * 2.6f ) );

			glm::vec3 center( fx - 0.5f, wy, fz - 0.5f );
			float yaw     = u01( rng ) * 6.28318f;
			float tilt    = ( shapeType == 2 ) ? ( 0.25f + u01( rng ) * 0.35f ) : ( ( u01( rng ) - 0.5f ) * 0.22f );
			glm::mat3 rot = glm::mat3( glm::rotate( glm::mat4( 1.0f ), yaw, glm::vec3( 0, 1, 0 ) ) ) *
					glm::mat3( glm::rotate( glm::mat4( 1.0f ), tilt, glm::vec3( 1, 0, 0 ) ) );

			rockHull_t hull{ center, ext, {}, glm::vec3( 0.38f + u01( rng ) * 0.20f ) * glm::vec3( 1.04f, 0.99f, 0.94f ) };
			const std::array< float, 6 > lens{ { ext.x, ext.x, ext.y, ext.y, ext.z, ext.z } };
			for ( int a = 0; a < 6; ++a )
				hull.planes.push_back( glm::vec4( rot * axes[ a ], lens[ a ] * ( 0.85f + 0.25f * u01( rng ) ) ) );
			for ( int c = 0; c < 4; ++c ) {
				glm::vec3 n = glm::normalize(
				    rot * glm::vec3( u01( rng ) - 0.5f, ( c == 0 ) ? 0.85f : ( u01( rng ) - 0.4f ), u01( rng ) - 0.5f ) );
				float rProj = std::abs( glm::dot( n, rot * glm::vec3( ext.x, 0, 0 ) ) ) +
					      std::abs( glm::dot( n, rot * glm::vec3( 0, ext.y, 0 ) ) ) +
					      std::abs( glm::dot( n, rot * glm::vec3( 0, 0, ext.z ) ) );
				hull.planes.push_back( glm::vec4( n, rProj * ( 0.68f + 0.22f * u01( rng ) ) ) );
			}
			rockHulls.push_back( std::move( hull ) );
		}
		buildRockCache();
		cachedValleyAO.assign( size_t( DIM_XZ ) * DIM_XZ, 1.0f );
		for ( uint32_t vz = 0; vz < DIM_XZ; vz += 4 ) {
			for ( uint32_t vx = 0; vx < DIM_XZ; vx += 4 ) {
				float occ = 0.0f, hC = exactSurfY[ idx( vx, vz ) ];
				const int offs[ 4 ][ 2 ] = { { -3, 0 }, { 3, 0 }, { 0, -3 }, { 0, 3 } };
				for ( int k = 0; k < 4; ++k ) {
					uint32_t sx = uint32_t( std::clamp( int( vx ) + offs[ k ][ 0 ], 0, int( DIM_XZ ) - 1 ) );
					uint32_t sz = uint32_t( std::clamp( int( vz ) + offs[ k ][ 1 ], 0, int( DIM_XZ ) - 1 ) );
					float dh    = std::max( 0.0f, exactSurfY[ idx( sx, sz ) ] - hC );
					occ += dh / ( dh + 1.8f );
				}
				cachedValleyAO[ idx( vx, vz ) ] = std::clamp( 1.0f - occ * 0.16f, 0.52f, 1.0f );
			}
		}
	}

	void buildRockCache() {
		cachedRockVerts.clear();
		const std::array< glm::vec3, 6 > axes{ { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } } };
		const std::array< glm::vec3, 6 > fT{ { { 0, 0, 1 }, { 0, 0, -1 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { -1, 0, 0 } } };
		const std::array< glm::vec3, 6 > fB{ { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }, { 0, 1, 0 }, { 0, 1, 0 } } };
		const glm::vec3 sunRef = glm::normalize( glm::vec3( 0.45f, 0.85f, 0.35f ) );
		for ( const auto& rk : rockHulls ) {
			auto evalR = [ & ]( glm::vec3 dir ) -> float {
				float tMin = 1e9f;
				for ( const auto& pl : rk.planes ) {
					float d = glm::dot( glm::vec3( pl ), dir );
					if ( d > 1e-4f ) tMin = std::min( tMin, pl.w / d );
				}
				return std::max( 0.001f, tMin );
			};
			for ( int f = 0; f < 6; ++f ) {
				auto pt = [ & ]( int iu, int iv ) -> glm::vec3 {
					glm::vec3 dir = glm::normalize( axes[ f ] + fT[ f ] * ( -1.0f + 0.6667f * float( iu ) ) +
									fB[ f ] * ( -1.0f + 0.6667f * float( iv ) ) );
					return rk.center + dir * evalR( dir );
				};
				float fLit     = 0.58f + 0.42f * std::max( 0.0f, glm::dot( axes[ f ], sunRef ) );
				glm::vec3 fCol = rk.color * fLit;
				for ( int iv = 0; iv < 3; ++iv ) {
					for ( int iu = 0; iu < 3; ++iu ) {
						glm::vec3 p00 = pt( iu, iv ), p10 = pt( iu + 1, iv ), p11 = pt( iu + 1, iv + 1 ),
							  p01 = pt( iu, iv + 1 );
						glm::vec3 n1  = glm::normalize( glm::cross( p10 - p00, p11 - p00 ) );
						glm::vec3 n2  = glm::normalize( glm::cross( p11 - p00, p01 - p00 ) );
						cachedRockVerts.push_back( { p00, n1, fCol } );
						cachedRockVerts.push_back( { p10, n1, fCol * 0.94f } );
						cachedRockVerts.push_back( { p11, n1, fCol * 1.04f } );
						cachedRockVerts.push_back( { p00, n2, fCol } );
						cachedRockVerts.push_back( { p11, n2, fCol * 1.04f } );
						cachedRockVerts.push_back( { p01, n2, fCol * 0.92f } );
					}
				}
			}
		}
	}

	bool isInsideRock( glm::vec3 wp, float margin = 0.0f ) const {
		for ( const auto& rk : rockHulls ) {
			glm::vec3 rel = wp - rk.center;
			if ( std::abs( rel.x ) > rk.halfExtents.x * 1.5f + margin || std::abs( rel.y ) > rk.halfExtents.y * 1.5f + margin ||
			     std::abs( rel.z ) > rk.halfExtents.z * 1.5f + margin )
				continue;
			bool inside = true;
			for ( const auto& pl : rk.planes ) {
				if ( glm::dot( glm::vec3( pl ), rel ) > pl.w + margin ) {
					inside = false;
					break;
				}
			}
			if ( inside ) return true;
		}
		return false;
	}
	void buildSceneMesh( bool hideGround, std::vector< meshVertex_t >& outVerts ) const {
		outVerts.clear();
		const uint32_t step = 2;

		const uint32_t edgeC = DIM_XZ - step;
		const float invS     = 1.0f / float( edgeC );

		auto pushTri = [ & ]( glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 colA, glm::vec3 colB, glm::vec3 colC ) {
			glm::vec3 n = glm::normalize( glm::cross( b - a, c - a ) );
			outVerts.push_back( { a, n, colA } );
			outVerts.push_back( { b, n, colB } );
			outVerts.push_back( { c, n, colC } );
		};

		for ( uint32_t z = 0; z < edgeC; z += step ) {
			for ( uint32_t x = 0; x < edgeC; x += step ) {
				float x0 = float( x ) * invS - 0.5f;
				float x1 = float( x + step ) * invS - 0.5f;
				float z0 = float( z ) * invS - 0.5f;
				float z1 = float( z + step ) * invS - 0.5f;

				size_t i00 = idx( x, z ), i10 = idx( x + step, z ), i01 = idx( x, z + step ), i11 = idx( x + step, z + step );

				if ( !hideGround ) {
					auto smoothN = [ & ]( uint32_t vx, uint32_t vz ) -> glm::vec3 {
						uint32_t xl = ( vx > 2u ) ? ( vx - 2u ) : 0u, xr = std::min( DIM_XZ - 1u, vx + 2u );
						uint32_t zd = ( vz > 2u ) ? ( vz - 2u ) : 0u, zu = std::min( DIM_XZ - 1u, vz + 2u );
						float dX = ( exactSurfY[ idx( xr, vz ) ] - exactSurfY[ idx( xl, vz ) ] ) /
							   ( 256.0f * float( xr - xl ) * invS );
						float dZ = ( exactSurfY[ idx( vx, zu ) ] - exactSurfY[ idx( vx, zd ) ] ) /
							   ( 256.0f * float( zu - zd ) * invS );
						return glm::normalize( glm::vec3( -dX, 1.0f, -dZ ) );
					};
					glm::vec3 p00( x0, exactSurfY[ i00 ] / 256.0f, z0 ), p10( x1, exactSurfY[ i10 ] / 256.0f, z0 );
					glm::vec3 p01( x0, exactSurfY[ i01 ] / 256.0f, z1 ), p11( x1, exactSurfY[ i11 ] / 256.0f, z1 );
					glm::vec3 n00 = smoothN( x, z ), n10 = smoothN( x + step, z ), n01 = smoothN( x, z + step ),
						  n11 = smoothN( x + step, z + step );
					glm::vec3 c00 = surfColor[ i00 ] * cachedValleyAO[ ( ( z >> 2 ) << 2 ) * DIM_XZ + ( ( x >> 2 ) << 2 ) ];
					glm::vec3 c10 =
					    surfColor[ i10 ] * cachedValleyAO[ ( ( z >> 2 ) << 2 ) * DIM_XZ + ( ( ( x + step ) >> 2 ) << 2 ) ];
					glm::vec3 c01 =
					    surfColor[ i01 ] * cachedValleyAO[ ( ( ( z + step ) >> 2 ) << 2 ) * DIM_XZ + ( ( x >> 2 ) << 2 ) ];
					glm::vec3 c11 = surfColor[ i11 ] *
							cachedValleyAO[ ( ( ( z + step ) >> 2 ) << 2 ) * DIM_XZ + ( ( ( x + step ) >> 2 ) << 2 ) ];
					auto pushSmooth = [ & ]( glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 na, glm::vec3 nb, glm::vec3 nc,
								 glm::vec3 ca, glm::vec3 cb, glm::vec3 cc ) {
						outVerts.push_back( { a, na, ca } );
						outVerts.push_back( { b, nb, cb } );
						outVerts.push_back( { c, nc, cc } );
					};
					if ( std::abs( p00.y - p11.y ) <= std::abs( p10.y - p01.y ) ) {
						pushSmooth( p00, p01, p11, n00, n01, n11, c00, c01, c11 );
						pushSmooth( p00, p11, p10, n00, n11, n10, c00, c11, c10 );
					} else {
						pushSmooth( p00, p01, p10, n00, n01, n10, c00, c01, c10 );
						pushSmooth( p10, p01, p11, n10, n01, n11, c10, c01, c11 );
					}
				} else {
					glm::vec3 b00( x0, bedrockY[ i00 ] / 256.0f, z0 ), b10( x1, bedrockY[ i10 ] / 256.0f, z0 );
					glm::vec3 b01( x0, bedrockY[ i01 ] / 256.0f, z1 ), b11( x1, bedrockY[ i11 ] / 256.0f, z1 );
					glm::vec3 rockCol( 0.26f, 0.23f, 0.24f );
					pushTri( b00, b01, b11, rockCol, rockCol, rockCol );
					pushTri( b00, b11, b10, rockCol, rockCol, rockCol );

					if ( aquiferHead[ i00 ] - bedrockY[ i00 ] > 0.45f ) {
						glm::vec3 w00( x0, aquiferHead[ i00 ] / 256.0f, z0 ), w10( x1, aquiferHead[ i10 ] / 256.0f, z0 );
						glm::vec3 w01( x0, aquiferHead[ i01 ] / 256.0f, z1 ), w11( x1, aquiferHead[ i11 ] / 256.0f, z1 );
						glm::vec3 aqCol( 0.10f, 0.48f, 0.92f );
						pushTri( w00, w01, w11, aqCol, aqCol, aqCol );
						pushTri( w00, w11, w10, aqCol, aqCol, aqCol );
					}
				}
			}
		}

		if ( !hideGround ) {
			auto pushWallQuad = [ & ]( glm::vec3 b0, glm::vec3 b1, glm::vec3 t1, glm::vec3 t0, glm::vec3 nrm ) {
				float gy      = 0.5f * ( t0.y + t1.y ) * 256.0f;
				float strata  = 0.90f + 0.10f * std::cos( ( b0.x + b0.z ) * 19.0f );
				glm::vec3 top = glm::vec3( 0.36f, 0.25f, 0.16f ) * strata;
				glm::vec3 bot = glm::vec3( 0.24f, 0.23f, 0.27f ) * strata;
				outVerts.push_back( { b0, nrm, bot } );
				outVerts.push_back( { b1, nrm, bot } );
				outVerts.push_back( { t1, nrm, top } );
				outVerts.push_back( { b0, nrm, bot } );
				outVerts.push_back( { t1, nrm, top } );
				outVerts.push_back( { t0, nrm, top } );
			};
			for ( uint32_t i = 0; i < edgeC; i += step ) {
				float u0 = float( i ) * invS - 0.5f;
				float u1 = float( i + step ) * invS - 0.5f;
				float yB = 0.004f;
				pushWallQuad( { u0, yB, -0.5f }, { u1, yB, -0.5f }, { u1, exactSurfY[ idx( i + step, 0 ) ] / 256.0f, -0.5f },
					      { u0, exactSurfY[ idx( i, 0 ) ] / 256.0f, -0.5f }, { 0, 0, -1 } );
				pushWallQuad( { u1, yB, 0.5f }, { u0, yB, 0.5f }, { u0, exactSurfY[ idx( i, edgeC ) ] / 256.0f, 0.5f },
					      { u1, exactSurfY[ idx( i + step, edgeC ) ] / 256.0f, 0.5f }, { 0, 0, 1 } );
				pushWallQuad( { -0.5f, yB, u1 }, { -0.5f, yB, u0 }, { -0.5f, exactSurfY[ idx( 0, i ) ] / 256.0f, u0 },
					      { -0.5f, exactSurfY[ idx( 0, i + step ) ] / 256.0f, u1 }, { -1, 0, 0 } );
				pushWallQuad( { 0.5f, yB, u0 }, { 0.5f, yB, u1 }, { 0.5f, exactSurfY[ idx( edgeC, i + step ) ] / 256.0f, u1 },
					      { 0.5f, exactSurfY[ idx( edgeC, i ) ] / 256.0f, u0 }, { 1, 0, 0 } );
			}
		}

		outVerts.insert( outVerts.end(), cachedRockVerts.begin(), cachedRockVerts.end() );
	}
};

#endif