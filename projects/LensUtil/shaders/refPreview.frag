#version 460
#extension GL_EXT_samplerless_texture_functions : require
#include "bindlessTypes.h"

struct gpuInterface_t {
	float radius;
	float axisPos;
	float semiAperture;
	float cosTerm;
	float frontCauchyA;
	float frontCauchyB;
	float backCauchyA;
	float backCauchyB;
	int interfaceCode;
	int pad0;
	int pad1;
	int pad2;
};

layout( set = 1, binding = 0 ) uniform RefParams {
	vec4 panZoomAngle; // xy = panUV, z = zoom, w = angleRad
	uvec4 texInfo;	   // x = texId, y = valid, z = viewW, w = viewH
	vec4 zeroMarker;   // xy = originImgPos, z = hasZero (1/0), w = flags
	vec4 scaleMarkers; // xy = ptA, zw = ptB (in image plane)
	vec4 lensOverlay;  // x = imgUnitsPerMm, y = numInterfaces, z = selectedRow, w = showArcs
	vec4 filmMeta;	   // x = totalThickMm, y = maxSemiApMm, z = filmHalfHMm, w = showFilmPlane (1/0)
	gpuInterface_t interfaces[ 32 ];
};

layout( location = 0 ) out vec4 outColor;

float sdSegment( vec2 p, vec2 a, vec2 b ) {
	vec2 pa = p - a, ba = b - a;
	float h = clamp( dot( pa, ba ) / max( 1e-8, dot( ba, ba ) ), 0.0, 1.0 );
	return length( pa - ba * h );
}

float distOpticalSurface( vec2 pMm, float R, float axisPos, float semiAp ) {
	if ( abs( R ) < 1e-4 ) return sdSegment( pMm, vec2( axisPos, -semiAp ), vec2( axisPos, semiAp ) );
	float absR = abs( R );
	float sa = min( semiAp, absR * 0.999 );
	vec2 c = vec2( axisPos + R, 0.0 );
	vec2 rel = pMm - c;
	float sgnR = sign( R );
	if ( ( rel.x * sgnR ) <= 0.0 && abs( rel.y ) <= sa ) {
		float len = length( rel );
		if ( len > 1e-6 ) return abs( len - absR );
	}
	float sagX = axisPos + R - sgnR * sqrt( max( 0.0, absR * absR - sa * sa ) );
	return min( length( pMm - vec2( sagX, sa ) ), length( pMm - vec2( sagX, -sa ) ) );
}

// color helper
#include "glassDiagram.glsl"

vec2 getRimPtDraft( gpuInterface_t itf ) {
	if ( abs( itf.radius ) < 1e-4 ) return vec2( itf.axisPos, itf.semiAperture );
	float absR = abs( itf.radius );
	float sa = min( itf.semiAperture, absR * 0.999 );
	float sgnR = sign( itf.radius );
	return vec2( itf.axisPos + itf.radius - sgnR * sqrt( max( 0.0, absR * absR - sa * sa ) ), sa );
}

float evalSurfXDraft( gpuInterface_t itf, float y ) {
	if ( abs( itf.radius ) < 1e-4 ) return itf.axisPos;
	float absR = abs( itf.radius );
	float yCl = min( abs( y ), absR * 0.999 );
	return itf.axisPos + itf.radius - sign( itf.radius ) * sqrt( max( 0.0, absR * absR - yCl * yCl ) );
}

bool isInsideElementSym( vec2 pMm, gpuInterface_t frontItf, gpuInterface_t backItf ) {
	float ay = abs( pMm.y );
	vec2 rimA = getRimPtDraft( frontItf );
	vec2 rimB = getRimPtDraft( backItf );
	if ( ay > max( rimA.y, rimB.y ) ) return false;
	if ( ay > min( rimA.y, rimB.y ) ) {
		if ( rimA.y > rimB.y && pMm.x > rimB.x ) return false;
		if ( rimB.y > rimA.y && pMm.x < rimA.x ) return false;
	}
	float xF = evalSurfXDraft( frontItf, ay );
	float xB = evalSurfXDraft( backItf, ay );
	return ( pMm.x >= min( xF, xB ) && pMm.x <= max( xF, xB ) );
}
void main() {
	vec2 res = max( vec2( 1.0 ), vec2( texInfo.zw ) );
	vec2 uv = gl_FragCoord.xy / res;
	vec3 bg = vec3( 0.045, 0.052, 0.078 );

	ivec2 tSz = ( texInfo.y != 0u && texInfo.x != 0xFFFFFFFFu ) ? textureSize( globalTextures[ nonuniformEXT( texInfo.x ) ], 0 ) : ivec2( 1 );
	float imgAr = float( max( 1, tSz.x ) ) / float( max( 1, tSz.y ) );
	float scrAr = res.x / res.y;

	vec2 p = ( uv - 0.5 ) * vec2( scrAr, 1.0 );
	p = ( p - panZoomAngle.xy ) / max( 0.05, panZoomAngle.z );
	float c = cos( -panZoomAngle.w ), s = sin( -panZoomAngle.w );
	p = vec2( p.x * c - p.y * s, p.x * s + p.y * c );

	vec3 col = bg;
	if ( texInfo.y != 0u && texInfo.x != 0xFFFFFFFFu ) {
		vec2 texUV = vec2( p.x / imgAr, p.y ) + 0.5;
		if ( texUV.x >= 0.0 && texUV.x <= 1.0 && texUV.y >= 0.0 && texUV.y <= 1.0 ) {
			vec4 sampleCol = sampleBindless( texInfo.x, SAMPLER_LINEAR_CLAMP, texUV );
			col = mix( bg, sampleCol.rgb, sampleCol.a );
		}
	}

	float pxUnit = 1.0 / ( res.y * max( 0.05, panZoomAngle.z ) );
	vec2 origin = ( zeroMarker.z > 0.5 ) ? zeroMarker.xy : vec2( 0.0 );
	float imgPerMm = lensOverlay.x;

	float minorStep = ( imgPerMm > 1e-6 ) ? ( 2.0 * imgPerMm ) : 0.025;
	float majorStep = minorStep * 5.0;
	vec2 gMinor = abs( fract( ( p - origin ) / minorStep + 0.5 ) - 0.5 ) * minorStep;
	vec2 gMajor = abs( fract( ( p - origin ) / majorStep + 0.5 ) - 0.5 ) * majorStep;
	float gridAlpha = clamp( smoothstep( 1.0 * pxUnit, 0.2 * pxUnit, min( gMinor.x, gMinor.y ) ) * 0.07 + smoothstep( 1.2 * pxUnit, 0.3 * pxUnit, min( gMajor.x, gMajor.y ) ) * 0.14, 0.0, 0.22 );
	vec3 gridTint = ( dot( col, vec3( 0.333 ) ) > 0.5 ) ? vec3( 0.08, 0.14, 0.24 ) : vec3( 0.55, 0.72, 0.95 );
	col = mix( col, gridTint, gridAlpha );

	int count = int( lensOverlay.y + 0.5 );
	int sel = int( floor( lensOverlay.z + 0.5 ) );
	if ( lensOverlay.w > 0.5 && count > 0 && imgPerMm > 1e-6 ) {
		vec2 pMm = ( p - origin ) / imgPerMm;
		float pxMm = pxUnit / imgPerMm;

		const float invTerm = ( 1.0 / ( 0.48613 * 0.48613 ) ) - ( 1.0 / ( 0.65627 * 0.65627 ) );
		for ( int i = 0; i + 1 < count && i < 32; ++i ) {
			gpuInterface_t itf = interfaces[ i ];
			if ( ( itf.interfaceCode == 1 || itf.interfaceCode == 3 ) && isInsideElementSym( pMm, itf, interfaces[ i + 1 ] ) ) {
				float ndD = itf.backCauchyA + itf.backCauchyB / ( 0.58756 * 0.58756 );
				float vd = ( itf.backCauchyB > 1e-7 ) ? ( ( ndD - 1.0 ) / ( itf.backCauchyB * invTerm ) ) : 89.3;
				vec3 gTint = evalGlassDiagramColor( ndD, vd );
				col = mix( col, gTint, 0.24 );
			}
		}

		for ( int i = 0; i < count && i < 32; ++i ) {
			gpuInterface_t itf = interfaces[ i ];
			bool isSel = ( i == sel );
			float wPx = isSel ? 2.6 : 1.8;

			if ( itf.interfaceCode == 0 ) {
				float outY = itf.semiAperture + 0.33 * max( 1.0, filmMeta.y );
				float dStop = sdSegment( vec2( pMm.x, abs( pMm.y ) ), vec2( itf.axisPos, itf.semiAperture ), vec2( itf.axisPos, outY ) );
				float mask = smoothstep( wPx * pxMm, 0.45 * pxMm, dStop );
				if ( mask > 0.001 ) col = mix( col, isSel ? vec3( 1.00, 0.84, 0.15 ) : vec3( 0.96, 0.24, 0.30 ), mask * 0.95 );
			} else {
				float dMm = distOpticalSurface( pMm, itf.radius, itf.axisPos, itf.semiAperture );
				float mask = smoothstep( wPx * pxMm, 0.45 * pxMm, dMm );
				if ( mask > 0.001 ) {
					vec3 arcCol = isSel ? vec3( 1.00, 0.84, 0.15 ) : ( itf.interfaceCode == 1 ) ? vec3( 0.05, 0.72, 0.95 ) : ( itf.interfaceCode == 2 ) ? vec3( 0.12, 0.82, 0.52 ) : vec3( 0.85, 0.45, 0.95 );
					col = mix( col, arcCol, mask * ( isSel ? 0.96 : 0.88 ) );
				}
			}
		}

		if ( filmMeta.w > 0.5 && count >= 2 ) {
			float filmX = filmMeta.x, filmH = filmMeta.z, capW = max( 1.5, filmX * 0.025 );
			float dFilm = min( sdSegment( pMm, vec2( filmX, -filmH ), vec2( filmX, filmH ) ), sdSegment( vec2( pMm.x, abs( pMm.y ) ), vec2( filmX - capW, filmH ), vec2( filmX + capW, filmH ) ) );
			col = mix( col, vec3( 0.98, 0.55, 0.22 ), smoothstep( 2.0 * pxMm, 0.45 * pxMm, dFilm ) * 0.95 );
		}
	}

	uint flags = uint( zeroMarker.w + 0.5 );
	if ( zeroMarker.z > 0.5 ) {
		vec2 d0 = p - zeroMarker.xy;
		float m0 = clamp( max( smoothstep( 1.2 * pxUnit, 0.4 * pxUnit, abs( d0.y ) ) * 0.35, max( max( smoothstep( 1.8 * pxUnit, 0.6 * pxUnit, abs( d0.y ) ) * step( abs( d0.x ), 18.0 * pxUnit ), smoothstep( 1.8 * pxUnit, 0.6 * pxUnit, abs( d0.x ) ) * step( abs( d0.y ), 18.0 * pxUnit ) ), smoothstep( 1.6 * pxUnit, 0.5 * pxUnit, abs( length( d0 ) - 7.0 * pxUnit ) ) ) ), 0.0, 1.0 );
		col = mix( col, vec3( 0.10, 0.85, 0.95 ), m0 );
	}
	if ( ( flags & 1u ) != 0u ) col = mix( col, vec3( 1.0, 0.55, 0.15 ), smoothstep( 5.5 * pxUnit, 4.0 * pxUnit, length( p - scaleMarkers.xy ) ) );
	if ( ( flags & 2u ) != 0u ) {
		float rB = smoothstep( 5.5 * pxUnit, 4.0 * pxUnit, length( p - scaleMarkers.zw ) );
		float seg = smoothstep( 1.8 * pxUnit, 0.6 * pxUnit, sdSegment( p, scaleMarkers.xy, scaleMarkers.zw ) );
		col = mix( col, vec3( 1.0, 0.68, 0.18 ), max( rB, seg * 0.9 ) );
	}
	if ( ( flags & 4u ) != 0u ) {
		vec2 aPt = vec2( interfaces[ 31 ].frontCauchyA, interfaces[ 31 ].frontCauchyB );
		col = mix( col, vec3( 0.15, 0.95, 0.85 ), smoothstep( 5.5 * pxUnit, 4.0 * pxUnit, length( p - aPt ) ) );
		if ( ( flags & 8u ) != 0u ) {
			vec2 bPt = vec2( interfaces[ 31 ].backCauchyA, interfaces[ 31 ].backCauchyB );
			col = mix( col, vec3( 0.15, 0.95, 0.85 ), smoothstep( 5.5 * pxUnit, 4.0 * pxUnit, length( p - bPt ) ) );
			float dzU = bPt.x - aPt.x;
			float saU = abs( bPt.y - origin.y );
			if ( saU > 1e-5 ) {
				float rU = ( abs( dzU ) > 1e-5 ) ? ( ( dzU * dzU + saU * saU ) / ( 2.0 * dzU ) ) : 0.0;
				float dArcU = distOpticalSurface( vec2( p.x, p.y - origin.y ), rU, aPt.x, saU );
				col = mix( col, vec3( 0.15, 0.95, 0.85 ), smoothstep( 2.2 * pxUnit, 0.5 * pxUnit, dArcU ) * 0.95 );
			}
		}
	}
	if ( ( flags & 16u ) != 0u ) {
		vec2 tA = vec2( interfaces[ 30 ].frontCauchyA, interfaces[ 30 ].frontCauchyB );
		col = mix( col, vec3( 1.00, 0.78, 0.22 ), smoothstep( 5.5 * pxUnit, 4.0 * pxUnit, length( p - tA ) ) );
		if ( ( flags & 32u ) != 0u ) {
			vec2 tB = vec2( interfaces[ 30 ].backCauchyA, interfaces[ 30 ].backCauchyB );
			col = mix( col, vec3( 1.00, 0.78, 0.22 ), smoothstep( 5.5 * pxUnit, 4.0 * pxUnit, length( p - tB ) ) );
			col = mix( col, vec3( 1.00, 0.78, 0.22 ), smoothstep( 2.2 * pxUnit, 0.5 * pxUnit, sdSegment( p, tA, tB ) ) * 0.95 );
		}
	}
	outColor = vec4( col, 1.0 );
}
