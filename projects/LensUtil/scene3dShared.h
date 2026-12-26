#ifndef SCENE3DSHARED_H
#define SCENE3DSHARED_H

#include "bvhSystem.h"
#include "lens.h"
#include <algorithm>
#include <cmath>

inline void appendGlobeTheaterScene( bvhAccel_t& bvh, glm::vec3 target, float maxLensR ) {
	( void )maxLensR;
	const float roomR = 460.0f, galR = 376.0f, ocuR = 310.0f;
	const float yFloor = -190.0f, yTop = 190.0f;
	const float sideHalf = roomR * std::tan( 3.14159265f / 8.0f );
	const float galHalf = galR * std::tan( 3.14159265f / 8.0f );

	// Flat sandy yard floor
	bvh.addPrimitive( bvhPrimitive_t::makePomQuad( target + glm::vec3( 0.0f, yFloor, 0.0f ), { 1.0f, 0.0f, 0.0f }, roomR * 1.09f, { 0.0f, 0.0f, -1.0f }, roomR * 1.09f, { 0.54f, 0.49f, 0.42f }, 3500u, 0.0f ) );

	// 8 outer plaster/timber walls + 3 stacked gallery tiers around the yard (bay k=0 is the Stage)
	for ( int k = 0; k < 8; ++k ) {
		float a = float( k ) * 0.78539816f, ca = ( float( k ) + 0.5f ) * 0.78539816f;
		glm::vec3 nIn( -std::sin( a ), 0.0f, -std::cos( a ) ), uIn( -std::cos( a ), 0.0f, std::sin( a ) );
		glm::vec3 cDir( std::sin( ca ), 0.0f, std::cos( ca ) );

		// Outer wall (warm plaster / timber bays)
		bvh.addPrimitive( bvhPrimitive_t::makePomQuad( target - nIn * roomR + glm::vec3( 0.0f, ( yFloor + yTop ) * 0.5f, 0.0f ), uIn, sideHalf * 1.01f, { 0.0f, 1.0f, 0.0f }, ( yTop - yFloor ) * 0.5f, { 0.58f, 0.55f, 0.50f }, 3000u + uint32_t( k ), 0.0f ) );

		// Corner timber posts from floor to eave
		glm::vec3 postBase = target + cDir * ( galR / std::cos( 3.14159265f / 8.0f ) ) + glm::vec3( 0.0f, yFloor, 0.0f );
		bvh.addPrimitive( bvhPrimitive_t::makeCappedCone( postBase, 5.2f, glm::vec3( postBase.x, target.y + yTop + 42.0f, postBase.z ), 4.6f, { 0.24f, 0.14f, 0.07f }, 3820u + uint32_t( k ) ) );

		// Sloped thatched roof ring
		glm::vec3 rBot = target - nIn * ( roomR + 14.0f ) + glm::vec3( 0.0f, target.y + yTop + 36.0f, 0.0f );
		glm::vec3 rTop = target - nIn * ocuR + glm::vec3( 0.0f, target.y + yTop + 98.0f, 0.0f );
		bvh.addPrimitive( bvhPrimitive_t::makePomQuad( ( rBot + rTop ) * 0.5f, uIn, sideHalf * 1.06f, glm::normalize( rTop - rBot ), glm::length( rTop - rBot ) * 0.53f, { 0.34f, 0.29f, 0.18f }, 3850u + uint32_t( k ), 0.0f ) );

		if ( k == 0 ) {
			// Single emissive XOR stage backdrop + raised wooden thrust stage & canopy
			bvh.addPrimitive( bvhPrimitive_t::makePomQuad( target - nIn * ( roomR - 4.0f ) + glm::vec3( 0.0f, yFloor + 150.0f, 0.0f ), uIn, sideHalf * 0.88f, { 0.0f, 1.0f, 0.0f }, 120.0f, { 1.0f, 1.0f, 1.0f }, 3100u, 0.0f ) );
			glm::vec3 stgCtr = target - nIn * ( roomR - 68.0f ) + glm::vec3( 0.0f, yFloor + 26.0f, 0.0f );
			bvh.addPrimitive( bvhPrimitive_t::makePomQuad( stgCtr, uIn, sideHalf * 0.88f, -nIn, 64.0f, { 0.30f, 0.18f, 0.09f }, 3600u, 0.0f ) );
			bvh.addPrimitive( bvhPrimitive_t::makePomQuad( stgCtr + nIn * 64.0f - glm::vec3( 0.0f, 13.0f, 0.0f ), uIn, sideHalf * 0.88f, { 0.0f, 1.0f, 0.0f }, 13.0f, { 0.42f, 0.07f, 0.07f }, 3605u, 0.0f ) );
			for ( float sgn : { -1.0f, 1.0f } ) {
				glm::vec3 colBase = stgCtr + nIn * 54.0f + uIn * ( sgn * sideHalf * 0.72f );
				bvh.addPrimitive( bvhPrimitive_t::makeCappedCone( colBase, 5.5f, colBase + glm::vec3( 0.0f, 185.0f, 0.0f ), 4.8f, { 0.16f, 0.26f, 0.22f }, 3610u ) );
			}
			continue;
		}

		// 3 stacked wooden gallery tiers with floors, fascia boards, railings & balusters
		for ( int tier = 0; tier < 3; ++tier ) {
			float yTier = target.y + yFloor + 95.0f + float( tier ) * 95.0f;
			bvh.addPrimitive( bvhPrimitive_t::makePomQuad( target - nIn * ( ( roomR + galR ) * 0.5f ) + glm::vec3( 0.0f, yTier, 0.0f ), uIn, sideHalf * 1.01f, -nIn, ( roomR - galR ) * 0.51f, { 0.26f, 0.15f, 0.08f }, 3810u + uint32_t( k ), 0.0f ) );
			bvh.addPrimitive( bvhPrimitive_t::makePomQuad( target - nIn * galR + glm::vec3( 0.0f, yTier - 4.0f, 0.0f ), uIn, galHalf * 1.01f, { 0.0f, 1.0f, 0.0f }, 4.0f, { 0.30f, 0.18f, 0.09f }, 3810u + uint32_t( k ), 0.0f ) );
			glm::vec3 pA = target - nIn * galR - uIn * galHalf + glm::vec3( 0.0f, yTier, 0.0f );
			glm::vec3 pB = target - nIn * galR + uIn * galHalf + glm::vec3( 0.0f, yTier, 0.0f );
			bvh.addPrimitive( bvhPrimitive_t::makeCappedCone( pA + glm::vec3( 0.0f, 24.0f, 0.0f ), 2.2f, pB + glm::vec3( 0.0f, 24.0f, 0.0f ), 2.2f, { 0.32f, 0.19f, 0.10f }, 3830u + uint32_t( k ) ) );
			for ( int s = 1; s < 12; ++s ) {
				glm::vec3 bBase = glm::mix( pA, pB, float( s ) / 12.0f );
				bvh.addPrimitive( bvhPrimitive_t::makeCappedCone( bBase, 1.0f, bBase + glm::vec3( 0.0f, 24.0f, 0.0f ), 1.1f, { 0.28f, 0.17f, 0.09f }, 3830u + uint32_t( k ) ) );
			}
		}
	}
}

inline float traceSceneHitDistanceCpu( const bvhAccel_t& bvh, glm::vec3 ro, glm::vec3 rd ) {
	float bestT = 2500.0f;
	for ( const auto& pr : bvh.sortedPrims ) {
		uint32_t m = 0u;
		std::memcpy( &m, &pr.color.w, sizeof( uint32_t ) );
		uint32_t pType = m & 0xFu, gId = ( m >> 4u ) & 0xFFFu;
		if ( gId < 3000u ) continue;
		if ( pType == 4u || pType == 6u ) {
			glm::vec3 n = glm::normalize( glm::cross( glm::vec3( pr.p1 ), glm::vec3( pr.p2 ) ) );
			float denom = glm::dot( rd, n );
			if ( std::abs( denom ) < 1e-6f ) continue;
			float t = glm::dot( glm::vec3( pr.p0 ) - ro, n ) / denom;
			if ( t > 0.5f && t < bestT ) {
				glm::vec3 d = ( ro + rd * t ) - glm::vec3( pr.p0 );
				if ( std::abs( glm::dot( d, glm::vec3( pr.p1 ) ) ) <= pr.p0.w && std::abs( glm::dot( d, glm::vec3( pr.p2 ) ) ) <= pr.p1.w ) bestT = t;
			}
		} else if ( pType == 0u || pType == 1u ) {
			glm::vec3 oc = ro - glm::vec3( pr.p0 );
			float b = glm::dot( oc, rd ), disc = b * b - ( glm::dot( oc, oc ) - pr.p0.w * pr.p0.w );
			if ( disc >= 0.0f ) {
				float t = -b - std::sqrt( disc );
				if ( t > 0.5f && t < bestT ) bestT = t;
			}
		}
	}
	return bestT;
}
#endif