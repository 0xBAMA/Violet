#version 460
#extension GL_EXT_samplerless_texture_functions : require
#include "bindlessTypes.h"

struct prismParam_t {
	vec4 v0Height;
	vec4 v1TexId;
	vec4 v2Pick;
	vec4 uv01;
	vec4 uv2Scale;
	vec4 colorAmp;
};

layout( set = 1, binding = 0, std430 ) readonly buffer PrismBuffer {
	prismParam_t prisms[];
};

layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;

layout( location = 0 ) flat in uint inIndex;
layout( location = 0 ) out vec4 outFragColor;
layout( location = 1 ) out uvec2 outPickId;

vec2 hash2( uint s ) {
	s = ( s ^ 61u ) ^ ( s >> 16u );
	s *= 9u;
	s = s ^ ( s >> 4u );
	s *= 0x27d4eb2du;
	s	= s ^ ( s >> 15u );
	uint s2 = s * 747796405u + 2891336453u;
	return vec2( float( s ) / 4294967296.0, float( s2 ) / 4294967296.0 );
}

vec2 sampleDisk( vec2 u ) {
	float r = sqrt( u.x );
	float a = 6.2831853 * u.y;
	return vec2( r * cos( a ), r * sin( a ) );
}

bool intersectPrismBounds( vec3 ro, vec3 rd, vec3 b0, vec3 b1, vec3 b2, vec3 nrm, float height, out float tEnter, out float tExit, out vec3 enterNrm,
			   out int enterPlane ) {
	vec3 planesN[ 5 ];
	float planesD[ 5 ];
	planesN[ 0 ] = -nrm;
	planesD[ 0 ] = dot( -nrm, b0 );
	planesN[ 1 ] = nrm;
	planesD[ 1 ] = dot( nrm, b0 + nrm * height );

	vec3 geoNrm	= cross( b1 - b0, b2 - b0 );
	vec3 verts[ 3 ] = vec3[ 3 ]( b0, b1, b2 );
	for ( int i = 0; i < 3; ++i ) {
		vec3 e		 = verts[ ( i + 1 ) % 3 ] - verts[ i ];
		vec3 wallN	 = normalize( cross( e, geoNrm ) );
		planesN[ 2 + i ] = wallN;
		planesD[ 2 + i ] = dot( wallN, verts[ i ] );
	}

	tEnter	   = 0.0;
	tExit	   = 1e20;
	enterNrm   = nrm;
	enterPlane = 1;

	for ( int i = 0; i < 5; ++i ) {
		float dist  = dot( planesN[ i ], ro ) - planesD[ i ];
		float denom = dot( planesN[ i ], rd );
		if ( abs( denom ) < 1e-7 ) {
			if ( dist > 0.0 ) return false;
		} else {
			float t = -dist / denom;
			if ( denom < 0.0 ) {
				if ( t > tEnter ) {
					tEnter	   = t;
					enterNrm   = planesN[ i ];
					enterPlane = i;
				}
			} else {
				if ( t < tExit ) tExit = t;
			}
		}
	}
	return ( tExit >= tEnter && tExit > 0.0 );
}

vec2 evalBarycentricUV( vec3 pLocal, vec3 b0, vec3 b1, vec3 b2, vec2 uv0, vec2 uv1, vec2 uv2, float uvScale ) {
	vec3 v0	  = b1 - b0;
	vec3 v1	  = b2 - b0;
	vec3 v2	  = pLocal - b0;
	float d00 = dot( v0, v0 );
	float d01 = dot( v0, v1 );
	float d11 = dot( v1, v1 );
	float d20 = dot( v2, v0 );
	float d21 = dot( v2, v1 );
	float inv = 1.0 / max( 1e-8, d00 * d11 - d01 * d01 );
	float v	  = ( d11 * d20 - d01 * d21 ) * inv;
	float w	  = ( d00 * d21 - d01 * d20 ) * inv;
	float u	  = 1.0 - v - w;
	return ( u * uv0 + v * uv1 + w * uv2 ) * uvScale;
}

float sampleHeight( uint dispTexId, vec2 uv ) {
	if ( dispTexId == 0xFFFFu ) return 0.5;
	return sampleBindless( dispTexId, SAMPLER_LINEAR_REPEAT, uv ).r;
}

void main() {
	float w	 = float( pc.param0 & 0xFFFFu );
	float h	 = max( 1.0, float( ( pc.param0 >> 16u ) & 0xFFFFu ) );
	float rx = float( pc.param1 & 0xFFFFu );
	float ry = float( ( pc.param1 >> 16u ) & 0xFFFFu );
	float ar = w / h;

	prismParam_t pr = prisms[ inIndex ];
	float flip	= ( pr.colorAmp.a < 0.0 ) ? -1.0 : 1.0;
	float amp	= clamp( abs( pr.colorAmp.a ), 0.01, 1.0 );

	uint packedTex = floatBitsToUint( pr.v1TexId.w );
	uint dispTexId = ( packedTex >> 16u ) & 0xFFFFu;
	uint albTexId  = packedTex & 0xFFFFu;

	uint packedMeta = floatBitsToUint( pr.uv2Scale.w );
	uint armTexId	= ( packedMeta >> 16u ) & 0xFFFFu;
	uint norTexId	= packedMeta & 0xFFFFu;

	vec3 b0	     = pr.v0Height.xyz;
	vec3 b1	     = pr.v1TexId.xyz;
	vec3 b2	     = pr.v2Pick.xyz;
	float height = max( 1e-4, pr.v0Height.w );
	vec3 nrm     = normalize( cross( b1 - b0, b2 - b0 ) ) * flip;

	vec2 ndc = ( gl_FragCoord.xy / vec2( max( 1.0, w ), h ) ) * 2.0 - 1.0;
	vec3 ro	 = vec3( 0.0, 0.0, -1.35 / 0.55 );
	vec3 rd	 = normalize( vec3( ndc.x * ar * 0.55, ndc.y * 0.55, 1.0 ) );

	float tEnter, tExit;
	vec3 enterNrm;
	int enterPlane;
	if ( !intersectPrismBounds( ro, rd, b0, b1, b2, nrm, height, tEnter, tExit, enterNrm, enterPlane ) ) discard;

	uint rawPick  = floatBitsToUint( pr.v2Pick.w );
	uint wallMask = ( rawPick >> 29u ) & 0x7u;
	if ( wallMask == 0u ) wallMask = 0x7u;

	vec3 pStart  = ro + rd * tEnter;
	float hStart = dot( pStart - b0, nrm ) / height;
	vec2 uvStart = evalBarycentricUV( pStart - nrm * ( hStart * height ), b0, b1, b2, pr.uv01.xy, pr.uv01.zw, pr.uv2Scale.xy, pr.uv2Scale.z );
	float surfH0 = ( dispTexId == 0xFFFFu ) ? 0.0 : ( sampleHeight( dispTexId, uvStart ) * amp );

	if ( dispTexId == 0xFFFFu && albTexId == 0xFFFFu ) {
		vec3 hitPos   = ro + rd * tEnter;
		gl_FragDepth  = clamp( 0.50 - hitPos.z * 0.22, 0.001, 0.999 );
		vec3 lightDir = normalize( vec3( -0.45, -0.65, -0.60 ) );
		float ndl     = 0.45 + 0.55 * max( dot( enterNrm, lightDir ), 0.0 );
		outFragColor  = vec4( pr.colorAmp.rgb * ndl, 1.0 );
		outPickId     = uvec2( rawPick & 0x1FFFFFFFu, 0u );
		return;
	}
	if ( tEnter <= 1e-4 && hStart <= surfH0 + 1e-4 ) discard;

	float hitT   = -1.0;
	vec3 hitNrm  = enterNrm;
	vec2 hitUV   = uvStart;
	bool sideHit = false;

	bool isExteriorWall = ( enterPlane >= 2 ) && ( ( wallMask & ( 1u << uint( enterPlane - 2 ) ) ) != 0u );
	if ( isExteriorWall && hStart <= surfH0 + 1e-4 ) {
		hitT	= tEnter;
		hitNrm	= enterNrm;
		hitUV	= uvStart;
		sideHit = true;
	} else {
		vec3 pEnd  = ro + rd * tExit;
		float hEnd = dot( pEnd - b0, nrm ) / height;
		vec2 uvEnd = evalBarycentricUV( pEnd - nrm * ( hEnd * height ), b0, b1, b2, pr.uv01.xy, pr.uv01.zw, pr.uv2Scale.xy, pr.uv2Scale.z );

		vec2 texRes = vec2( 256.0 );
		if ( dispTexId != 0xFFFFu )
			texRes = clamp( vec2( textureSize( globalTextures[ nonuniformEXT( dispTexId ) ], 0 ) ), vec2( 16.0 ), vec2( 160.0 ) );

		vec2 g0	      = uvStart * texRes;
		vec2 g1	      = uvEnd * texRes;
		vec2 dG	      = g1 - g0;
		ivec2 cell    = ivec2( floor( g0 ) );
		ivec2 stepDir = ivec2( dG.x >= 0.0 ? 1 : -1, dG.y >= 0.0 ? 1 : -1 );
		vec2 tDelta   = vec2( abs( dG.x ) > 1e-7 ? abs( 1.0 / dG.x ) : 1e20, abs( dG.y ) > 1e-7 ? abs( 1.0 / dG.y ) : 1e20 );
		vec2 nextB    = vec2( dG.x >= 0.0 ? ( float( cell.x ) + 1.0 - g0.x ) : ( g0.x - float( cell.x ) ),
				      dG.y >= 0.0 ? ( float( cell.y ) + 1.0 - g0.y ) : ( g0.y - float( cell.y ) ) );
		vec2 tMax = vec2( abs( dG.x ) > 1e-7 ? nextB.x * tDelta.x : 1e20, abs( dG.y ) > 1e-7 ? nextB.y * tDelta.y : 1e20 );

		float prevU	= 0.0;
		float prevRayH	= hStart;
		float prevSurfH = surfH0;

		for ( int i = 0; i < 384; ++i ) {
			float nextU	= min( 1.0, min( tMax.x, tMax.y ) );
			float currU	= nextU;
			float currRayH	= mix( hStart, hEnd, currU );
			vec2 currUV	= mix( uvStart, uvEnd, currU );
			float currSurfH = sampleHeight( dispTexId, currUV ) * amp;

			if ( currRayH <= currSurfH ) {
				float uA = prevU, uB = currU;
				float fA = prevRayH - prevSurfH;
				float fB = currRayH - currSurfH;
				for ( int r = 0; r < 5; ++r ) {
					float wMix = clamp( fA / max( 1e-6, fA - fB ), 0.0, 1.0 );
					float uMid = mix( uA, uB, wMix );
					float rH   = mix( hStart, hEnd, uMid );
					vec2 mUV   = mix( uvStart, uvEnd, uMid );
					float sH   = sampleHeight( dispTexId, mUV ) * amp;
					float fMid = rH - sH;
					if ( fMid > 0.0 ) {
						uA = uMid;
						fA = fMid;
					} else {
						uB = uMid;
						fB = fMid;
					}
					hitT  = mix( tEnter, tExit, uMid );
					hitUV = mUV;
				}
				break;
			}
			if ( nextU >= 1.0 ) break;
			prevU	  = currU;
			prevRayH  = currRayH;
			prevSurfH = currSurfH;
			if ( tMax.x < tMax.y ) {
				tMax.x += tDelta.x;
				cell.x += stepDir.x;
			} else {
				tMax.y += tDelta.y;
				cell.y += stepDir.y;
			}
		}
	}

	if ( hitT < 0.0 ) discard;

	vec3 dp1   = b1 - b0;
	vec3 dp2   = b2 - b0;
	vec2 duv1  = pr.uv01.zw - pr.uv01.xy;
	vec2 duv2  = pr.uv2Scale.xy - pr.uv01.xy;
	float det  = duv1.x * duv2.y - duv1.y * duv2.x;
	float invD = ( abs( det ) > 1e-7 ) ? ( 1.0 / det ) : 0.0;
	vec3 tU	   = ( abs( det ) > 1e-7 ) ? normalize( ( dp1 * duv2.y - dp2 * duv1.y ) * invD ) : normalize( dp1 );
	vec3 tV	   = ( abs( det ) > 1e-7 ) ? normalize( ( dp2 * duv1.x - dp1 * duv2.x ) * invD ) : normalize( cross( nrm, tU ) );
	if ( !sideHit ) {
		if ( norTexId != 0xFFFFu ) {
			vec3 mapN = sampleBindless( norTexId, SAMPLER_LINEAR_REPEAT, hitUV ).xyz * 2.0 - 1.0;
			mapN.xy *= 1.65;
			hitNrm = normalize( tU * mapN.x + tV * mapN.y + nrm * max( 0.12, mapN.z ) );
		} else {
			float eps = 0.0035 * pr.uv2Scale.z;
			float hL  = sampleHeight( dispTexId, hitUV - vec2( eps, 0.0 ) ) * amp * height;
			float hR  = sampleHeight( dispTexId, hitUV + vec2( eps, 0.0 ) ) * amp * height;
			float hD  = sampleHeight( dispTexId, hitUV - vec2( 0.0, eps ) ) * amp * height;
			float hU  = sampleHeight( dispTexId, hitUV + vec2( 0.0, eps ) ) * amp * height;
			float dU  = ( hR - hL ) / ( 2.0 * eps * max( 0.05, length( b1 - b0 ) ) );
			float dV  = ( hU - hD ) / ( 2.0 * eps * max( 0.05, length( b2 - b0 ) ) );
			hitNrm	  = normalize( nrm - tU * dU - tV * dV );
		}
	}
	vec3 hitPos	 = ro + rd * hitT;
	gl_FragDepth	 = clamp( 0.50 - hitPos.z * 0.22, 0.001, 0.999 );
	float depthShade = clamp( 1.05 - hitPos.z * 0.14, 0.72, 1.15 );

	vec3 albedo = pr.colorAmp.rgb;
	if ( albTexId != 0xFFFFu ) albedo *= sampleBindless( albTexId, SAMPLER_LINEAR_REPEAT, hitUV ).rgb;

	float ao = 1.0, rough = 0.55, metallic = 0.0;
	if ( armTexId != 0xFFFFu ) {
		vec3 arm = sampleBindless( armTexId, SAMPLER_LINEAR_REPEAT, hitUV ).rgb;
		ao	 = mix( 0.45, 1.0, arm.r );
		rough	 = clamp( arm.g, 0.06, 0.98 );
		metallic = clamp( arm.b, 0.0, 1.0 );
	}

	vec3 viewDir = normalize( -rd );
	vec3 reflDir = reflect( -viewDir, hitNrm );
	float ndotv  = max( dot( hitNrm, viewDir ), 0.001 );
	vec3 F0	     = mix( vec3( 0.05 ), albedo, metallic );
	vec3 fresnel = F0 + ( 1.0 - F0 ) * pow( 1.0 - ndotv, 4.0 );

	vec3 areaCtr  = vec3( -0.35, -1.55, -1.15 );
	vec3 areaN    = vec3( 0.0, 1.0, 0.0 );
	vec2 areaHalf = vec2( 1.55, 1.35 );
	float rDenom  = dot( reflDir, areaN );
	float tPlane  = ( rDenom > 1e-4 ) ? dot( areaCtr - hitPos, areaN ) / rDenom : 2.5;
	vec3 pPlane   = hitPos + reflDir * clamp( tPlane, 0.05, 6.0 );
	vec2 clSpec   = clamp( vec2( pPlane.x - areaCtr.x, pPlane.z - areaCtr.z ), -areaHalf, areaHalf );
	vec3 specPt   = vec3( areaCtr.x + clSpec.x, areaCtr.y, areaCtr.z + clSpec.y );
	vec3 specL    = normalize( specPt - hitPos );
	vec2 clDiff   = clamp( vec2( hitPos.x - areaCtr.x, hitPos.z - areaCtr.z ), -areaHalf, areaHalf );
	vec3 diffL    = normalize( vec3( areaCtr.x + clDiff.x, areaCtr.y, areaCtr.z + clDiff.y ) - hitPos );

	float ndlSoft = clamp( dot( hitNrm, diffL ) * 0.55 + 0.45, 0.0, 1.0 );
	float hemiSky = clamp( 0.5 - 0.5 * hitNrm.y, 0.0, 1.0 );
	vec3 litAccum = albedo * ( 1.0 - metallic * 0.5 ) * ( vec3( 0.52 ) * ndlSoft + vec3( 0.22, 0.24, 0.30 ) * hemiSky + vec3( 0.14 ) ) * ao;

	float shin     = mix( 220.0, 8.0, rough * rough );
	float specArea = pow( max( dot( hitNrm, normalize( specL + viewDir ) ), 0.0 ), shin ) * mix( 0.55, 0.09, rough );
	litAccum += fresnel * specArea * max( 0.25, dot( hitNrm, specL ) );

	uint lightBase = pc.wangSeed;
	for ( uint i = 0u; i < 16u; ++i ) {
		vec3 lPos = prisms[ lightBase + i ].v0Height.xyz;
		vec3 lCol = prisms[ lightBase + i ].colorAmp.rgb;
		vec3 toL  = lPos - hitPos;
		float d2  = dot( toL, toL );
		float att = 0.036 / ( 0.035 + d2 );
		vec3 L	  = toL * inversesqrt( max( 1e-6, d2 ) );
		float ndl = max( dot( hitNrm, L ), 0.0 );
		vec3 H	  = normalize( L + viewDir );
		float sp  = pow( max( dot( hitNrm, H ), 0.0 ), shin ) * mix( 0.95, 0.16, rough );
		litAccum += ( albedo * ( 1.0 - metallic * 0.5 ) * ndl * ao + fresnel * sp * ( 0.35 + 0.65 * ndl ) ) * lCol * att;
	}

	vec3 hdr     = litAccum * depthShade;
	vec3 mapped  = ( hdr * ( 2.51 * hdr + 0.03 ) ) / ( hdr * ( 2.43 * hdr + 0.59 ) + 0.14 );
	outFragColor = vec4( clamp( mapped, 0.0, 1.0 ), 1.0 );
	outPickId    = uvec2( rawPick & 0x1FFFFFFFu, 0u );
}
