#version 460

// help for coloration
#include "glassDiagram.glsl"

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

struct gpuGroup_t {
	float startZ;
	float endZ;
	float power;
	int groupIdx;
};

layout( set = 1, binding = 0 ) uniform CrossSectionParams {
	vec4 fitBounds;
	vec4 systemMeta;
	vec4 chartMeta;
	vec4 iorAbbeRange;
	vec4 hoverMeta;
	gpuInterface_t interfaces[ 32 ];
	gpuGroup_t groups[ 16 ];
	vec4 rayPoints[ 36 ];
};

layout( location = 0 ) out vec4 outColor;
layout( location = 1 ) out uint outPickId;

// 4x6 crisp pixel bitmap glyphs:
// 0..9: digits, 10: '.', 11: '+', 12: '-',
// 13:'P', 14:'o', 15:'w', 16:'e', 17:'r', 18:'I', 19:'n', 20:'d', 21:'x', 22:'A', 23:'b'
uint getGlyphRowBits( int ch, int row ) {
	if ( row < 0 || row > 5 ) return 0u;
	if ( ch == 0 ) {
		const uint g[ 6 ] = uint[ 6 ]( 6u, 9u, 9u, 9u, 9u, 6u );
		return g[ row ];
	}
	if ( ch == 1 ) {
		const uint g[ 6 ] = uint[ 6 ]( 2u, 6u, 2u, 2u, 2u, 7u );
		return g[ row ];
	}
	if ( ch == 2 ) {
		const uint g[ 6 ] = uint[ 6 ]( 6u, 9u, 1u, 2u, 4u, 15u );
		return g[ row ];
	}
	if ( ch == 3 ) {
		const uint g[ 6 ] = uint[ 6 ]( 14u, 1u, 6u, 1u, 1u, 14u );
		return g[ row ];
	}
	if ( ch == 4 ) {
		const uint g[ 6 ] = uint[ 6 ]( 2u, 6u, 10u, 15u, 2u, 2u );
		return g[ row ];
	}
	if ( ch == 5 ) {
		const uint g[ 6 ] = uint[ 6 ]( 15u, 8u, 14u, 1u, 1u, 14u );
		return g[ row ];
	}
	if ( ch == 6 ) {
		const uint g[ 6 ] = uint[ 6 ]( 6u, 8u, 14u, 9u, 9u, 6u );
		return g[ row ];
	}
	if ( ch == 7 ) {
		const uint g[ 6 ] = uint[ 6 ]( 15u, 1u, 2u, 4u, 4u, 4u );
		return g[ row ];
	}
	if ( ch == 8 ) {
		const uint g[ 6 ] = uint[ 6 ]( 6u, 9u, 6u, 9u, 9u, 6u );
		return g[ row ];
	}
	if ( ch == 9 ) {
		const uint g[ 6 ] = uint[ 6 ]( 6u, 9u, 7u, 1u, 1u, 6u );
		return g[ row ];
	}
	if ( ch == 10 ) {
		return ( row == 5 ) ? 4u : 0u;
	}
	if ( ch == 11 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 2u, 7u, 2u, 0u, 0u );
		return g[ row ];
	}
	if ( ch == 12 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 7u, 0u, 0u, 0u );
		return g[ row ];
	}
	if ( ch == 13 ) {
		const uint g[ 6 ] = uint[ 6 ]( 14u, 9u, 14u, 8u, 8u, 8u );
		return g[ row ];
	}
	if ( ch == 14 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 6u, 9u, 9u, 6u );
		return g[ row ];
	}
	if ( ch == 15 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 9u, 9u, 15u, 6u );
		return g[ row ];
	}
	if ( ch == 16 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 6u, 15u, 8u, 7u );
		return g[ row ];
	}
	if ( ch == 17 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 11u, 12u, 8u, 8u );
		return g[ row ];
	}
	if ( ch == 18 ) {
		const uint g[ 6 ] = uint[ 6 ]( 14u, 4u, 4u, 4u, 4u, 14u );
		return g[ row ];
	}
	if ( ch == 19 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 14u, 9u, 9u, 9u );
		return g[ row ];
	}
	if ( ch == 20 ) {
		const uint g[ 6 ] = uint[ 6 ]( 1u, 1u, 7u, 9u, 9u, 7u );
		return g[ row ];
	}
	if ( ch == 21 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 9u, 6u, 6u, 9u );
		return g[ row ];
	}
	if ( ch == 22 ) {
		const uint g[ 6 ] = uint[ 6 ]( 6u, 9u, 9u, 15u, 9u, 9u );
		return g[ row ];
	}
	if ( ch == 24 ) {
		const uint g[ 6 ] = uint[ 6 ]( 2u, 4u, 4u, 4u, 4u, 2u );
		return g[ row ];
	}
	if ( ch == 25 ) {
		const uint g[ 6 ] = uint[ 6 ]( 4u, 2u, 2u, 2u, 2u, 4u );
		return g[ row ];
	}
	if ( ch == 26 ) {
		const uint g[ 6 ] = uint[ 6 ]( 4u, 0u, 4u, 4u, 4u, 4u );
		return g[ row ];
	}
	if ( ch == 27 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 14u, 9u, 14u, 8u );
		return g[ row ];
	}
	if ( ch == 28 ) {
		const uint g[ 6 ] = uint[ 6 ]( 4u, 14u, 4u, 4u, 4u, 3u );
		return g[ row ];
	}
	if ( ch == 29 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 7u, 9u, 7u, 1u, 6u );
		return g[ row ];
	}
	if ( ch == 30 ) {
		const uint g[ 6 ] = uint[ 6 ]( 0u, 0u, 9u, 9u, 9u, 7u );
		return g[ row ];
	}
	if ( ch == 23 ) {
		const uint g[ 6 ] = uint[ 6 ]( 8u, 8u, 14u, 9u, 9u, 14u );
		return g[ row ];
	}
	return 0u;
}

float sampleGlyph( int ch, ivec2 lp ) {
	if ( lp.x < 0 || lp.x >= 4 || lp.y < 0 || lp.y >= 6 ) return 0.0;
	uint bits = getGlyphRowBits( ch, lp.y );
	return float( ( bits >> uint( 3 - lp.x ) ) & 1u );
}

// Renders a 5-char title box ("Power", "Index", "Abbe ") slightly above a chart band
vec3 drawHeaderTag( vec3 baseCol, vec2 fragPx, vec2 boxPos, int tagId, vec3 textCol ) {
	int charCount = ( tagId == 0 ) ? 21 : 5;
	vec2 boxSize = vec2( float( charCount * 5 + 8 ), 13.0 );
	vec2 rel = fragPx - boxPos;
	if ( rel.x < 0.0 || rel.y < 0.0 || rel.x >= boxSize.x || rel.y >= boxSize.y ) return baseCol;

	vec3 bg = vec3( 0.065, 0.078, 0.125 );
	vec3 bdr = vec3( 0.28, 0.36, 0.52 );
	bool edge = ( rel.x < 1.0 || rel.y < 1.0 || rel.x >= boxSize.x - 1.0 || rel.y >= boxSize.y - 1.0 );
	vec3 outC = edge ? bdr : bg;

	// "group power (diopter)" = 29,17,14,30,27, -1, 27,14,15,16,17, -1, 24,20,26,14,27,28,16,17,25
	const int grpLbl[ 21 ] = int[ 21 ]( 29, 17, 14, 30, 27, -1, 27, 14, 15, 16, 17, -1, 24, 20, 26, 14, 27, 28, 16, 17, 25 );
	const int idxLbl[ 5 ] = int[ 5 ]( 18, 19, 20, 16, 21 );
	const int abbeLbl[ 5 ] = int[ 5 ]( 22, 23, 23, 16, -1 );

	ivec2 tp = ivec2( floor( rel - vec2( 4.0, 4.0 ) ) );
	if ( tp.y >= 0 && tp.y < 6 && tp.x >= 0 && tp.x < charCount * 5 ) {
		int ci = tp.x / 5;
		int gx = tp.x % 5;
		if ( ci < charCount && gx < 4 ) {
			int gId = ( tagId == 0 ) ? grpLbl[ ci ] : ( ( tagId == 1 ) ? idxLbl[ ci ] : abbeLbl[ ci ] );
			if ( gId >= 0 && sampleGlyph( gId, ivec2( gx, tp.y ) ) > 0.5 ) outC = textCol;
		}
	}
	return outC;
}

// Renders a positive decimal number with 3 or 1 fractional digits inside a compact dark pill
vec3 drawNumberBadge( vec3 baseCol, vec2 fragPx, vec2 boxPos, float val, int decimals, vec3 textCol ) {
	int digits[ 6 ];
	int count = 0;
	float v = max( 0.0, val );
	int scale = ( decimals == 3 ) ? 1000 : 10;
	int scaled = int( round( v * float( scale ) ) );
	int intPart = scaled / scale;
	int frac = scaled % scale;

	if ( intPart >= 10 ) digits[ count++ ] = ( intPart / 10 ) % 10;
	digits[ count++ ] = intPart % 10;
	digits[ count++ ] = 10; // '.'
	if ( decimals == 3 ) {
		digits[ count++ ] = ( frac / 100 ) % 10;
		digits[ count++ ] = ( frac / 10 ) % 10;
		digits[ count++ ] = frac % 10;
	} else {
		digits[ count++ ] = frac % 10;
	}

	vec2 boxSize = vec2( float( count * 5 + 6 ), 11.0 );
	vec2 rel = fragPx - boxPos;
	if ( rel.x < 0.0 || rel.y < 0.0 || rel.x >= boxSize.x || rel.y >= boxSize.y ) return baseCol;

	vec3 bg = vec3( 0.025, 0.030, 0.052 );
	vec3 bdr = vec3( 0.20, 0.26, 0.38 );
	bool edge = ( rel.x < 1.0 || rel.y < 1.0 || rel.x >= boxSize.x - 1.0 || rel.y >= boxSize.y - 1.0 );
	vec3 outC = mix( baseCol, edge ? bdr : bg, 0.88 );

	ivec2 tp = ivec2( floor( rel - vec2( 3.0, 3.0 ) ) );
	if ( tp.y >= 0 && tp.y < 6 && tp.x >= 0 ) {
		int ci = tp.x / 5;
		int gx = tp.x % 5;
		if ( ci < count && gx < 4 ) {
			if ( sampleGlyph( digits[ ci ], ivec2( gx, tp.y ) ) > 0.5 ) outC = textCol;
		}
	}
	return outC;
}

vec3 drawSignedNumberBadge( vec3 baseCol, vec2 fragPx, vec2 centerPos, float val, vec3 textCol ) {
	int digits[ 6 ];
	int count = 0;
	digits[ count++ ] = ( val >= 0.0 ) ? 11 : 12; // '+' or '-'
	float v = abs( val );
	int scaled = int( round( v * 10.0 ) );
	int intPart = scaled / 10;
	int frac = scaled % 10;

	if ( intPart >= 10 ) digits[ count++ ] = ( intPart / 10 ) % 10;
	digits[ count++ ] = intPart % 10;
	digits[ count++ ] = 10; // '.'
	digits[ count++ ] = frac % 10;

	vec2 boxSize = vec2( float( count * 5 + 6 ), 11.0 );
	vec2 boxPos = vec2( round( centerPos.x - boxSize.x * 0.5 ), round( centerPos.y ) );
	vec2 rel = fragPx - boxPos;
	if ( rel.x < 0.0 || rel.y < 0.0 || rel.x >= boxSize.x || rel.y >= boxSize.y ) return baseCol;

	vec3 bg = vec3( 0.025, 0.030, 0.052 );
	vec3 bdr = mix( vec3( 0.20, 0.26, 0.38 ), textCol, 0.35 );
	bool edge = ( rel.x < 1.0 || rel.y < 1.0 || rel.x >= boxSize.x - 1.0 || rel.y >= boxSize.y - 1.0 );
	vec3 outC = mix( baseCol, edge ? bdr : bg, 0.90 );

	ivec2 tp = ivec2( floor( rel - vec2( 3.0, 3.0 ) ) );
	if ( tp.y >= 0 && tp.y < 6 && tp.x >= 0 ) {
		int ci = tp.x / 5;
		int gx = tp.x % 5;
		if ( ci < count && gx < 4 ) {
			if ( sampleGlyph( digits[ ci ], ivec2( gx, tp.y ) ) > 0.5 ) outC = textCol;
		}
	}
	return outC;
}
vec3 getGroupColor( int idx );
vec3 evalGroupColorAtZ( float zMm, int groupCount ) {
	for ( int g = 0; g < groupCount && g < 16; ++g ) {
		if ( zMm >= groups[ g ].startZ && zMm <= groups[ g ].endZ ) return getGroupColor( groups[ g ].groupIdx );
	}
	return vec3( 0.96, 0.62, 0.26 );
}

vec3 getGroupColor( int idx ) {
	const vec3 PALETTE[ 8 ] = vec3[ 8 ]( vec3( 0.36, 0.68, 0.96 ), vec3( 0.96, 0.62, 0.26 ), vec3( 0.34, 0.84, 0.56 ), vec3( 0.86, 0.44, 0.88 ), vec3( 0.96, 0.82, 0.28 ), vec3( 0.28, 0.86, 0.88 ), vec3( 0.95, 0.42, 0.48 ), vec3( 0.66, 0.78, 0.98 ) );
	return PALETTE[ abs( idx ) % 8 ];
}

float sdSegment( vec2 p, vec2 a, vec2 b ) {
	vec2 pa = p - a, ba = b - a;
	float h = clamp( dot( pa, ba ) / max( 1e-8, dot( ba, ba ) ), 0.0, 1.0 );
	return length( pa - ba * h );
}

vec2 getRimPoint( gpuInterface_t itf ) {
	if ( abs( itf.radius ) < 1e-4 ) return vec2( itf.axisPos, itf.semiAperture );
	float absR = abs( itf.radius );
	float sa = min( itf.semiAperture, absR * 0.999 );
	float sgnR = sign( itf.radius );
	float sagX = itf.axisPos + itf.radius - sgnR * sqrt( max( 0.0, absR * absR - sa * sa ) );
	return vec2( sagX, sa );
}

float sdOpticalArcTop( vec2 p, gpuInterface_t itf ) {
	if ( abs( itf.radius ) < 1e-4 ) return sdSegment( p, vec2( itf.axisPos, 0.0 ), vec2( itf.axisPos, itf.semiAperture ) );
	float absR = abs( itf.radius );
	float sgnR = sign( itf.radius );
	vec2 c = vec2( itf.axisPos + itf.radius, 0.0 );
	vec2 rel = p - c;
	float len = length( rel );
	vec2 dir = vec2( -sgnR, 0.0 );
	if ( p.y >= 0.0 && len > 1e-6 && dot( rel / len, dir ) >= itf.cosTerm ) return abs( len - absR );
	vec2 rim = getRimPoint( itf );
	vec2 vertex = vec2( itf.axisPos, 0.0 );
	return min( length( p - rim ), length( p - vertex ) );
}

float sdBarrelEdgeTop( vec2 p, vec2 a, vec2 b ) {
	if ( abs( a.y - b.y ) < 1e-3 ) return sdSegment( p, a, b );
	vec2 corner = vec2( ( a.y > b.y ) ? b.x : a.x, max( a.y, b.y ) );
	return min( sdSegment( p, a, corner ), sdSegment( p, corner, b ) );
}

float drawFineBarGrid( float xMm, float pxMm, float localV, float bandPxH, int horizSubDivs ) {
	float gx2 = abs( fract( xMm / 2.0 + 0.5 ) - 0.5 ) * 2.0;
	float gx10 = abs( fract( xMm / 10.0 + 0.5 ) - 0.5 ) * 10.0;
	float vLine = smoothstep( 1.0 * pxMm, 0.25 * pxMm, gx2 ) * 0.22 + smoothstep( 1.2 * pxMm, 0.3 * pxMm, gx10 ) * 0.28;

	float pxV = 1.0 / max( 1.0, bandPxH );
	float gySub = abs( fract( localV * float( horizSubDivs ) + 0.5 ) - 0.5 ) / float( horizSubDivs );
	float hLine = smoothstep( 1.1 * pxV, 0.25 * pxV, gySub ) * 0.34;
	return clamp( max( vLine, hLine ), 0.0, 0.55 );
}

float evalSurfaceXAtY( gpuInterface_t itf, float y ) {
	if ( abs( itf.radius ) < 1e-4 ) return itf.axisPos;
	float absR = abs( itf.radius );
	float yCl = min( abs( y ), absR * 0.999 );
	float sgnR = sign( itf.radius );
	return itf.axisPos + itf.radius - sgnR * sqrt( max( 0.0, absR * absR - yCl * yCl ) );
}

bool isInsideElementTop( vec2 pMm, gpuInterface_t frontItf, gpuInterface_t backItf ) {
	if ( pMm.y < 0.0 ) return false;
	vec2 rimA = getRimPoint( frontItf );
	vec2 rimB = getRimPoint( backItf );
	float maxY = max( rimA.y, rimB.y );
	if ( pMm.y > maxY ) return false;
	if ( pMm.y > min( rimA.y, rimB.y ) ) {
		if ( rimA.y > rimB.y && pMm.x > rimB.x ) return false;
		if ( rimB.y > rimA.y && pMm.x < rimA.x ) return false;
	}
	float xFront = evalSurfaceXAtY( frontItf, pMm.y );
	float xBack = evalSurfaceXAtY( backItf, pMm.y );
	return ( pMm.x >= min( xFront, xBack ) && pMm.x <= max( xFront, xBack ) );
}
void main() {
	float spanX = max( 1.0, fitBounds.y - fitBounds.x );
	float topMaxY = max( 1.0, fitBounds.z );
	float axisPx = max( 32.0, fitBounds.w );
	float resX = max( 1.0, chartMeta.z );
	vec2 fragPx = gl_FragCoord.xy;
	float py = fragPx.y;
	float xMm = mix( fitBounds.x, fitBounds.y, fragPx.x / resX );
	float pxMm = spanX / resX;

	vec3 col = vec3( 0.045, 0.052, 0.082 );
	uint pickElemId = 0u;
	int ifaceCount = int( systemMeta.w + 0.5 );
	int groupCount = int( chartMeta.x + 0.5 );
	int rayCount = int( rayPoints[ 0 ].z + 0.5 );

	const float bandPx = 88.0;
	const float gapPx = 20.0;
	float sep1Py = axisPx + 7.0;

	if ( py <= sep1Py ) {
		float yMm = ( axisPx - py ) / axisPx * topMaxY;
		vec2 pMm = vec2( xMm, yMm );

		if ( yMm >= -2.0 * pxMm ) {
			vec2 gFine = abs( fract( pMm / 2.0 + 0.5 ) - 0.5 ) * 2.0;
			vec2 gMajor = abs( fract( pMm / 10.0 + 0.5 ) - 0.5 ) * 10.0;
			col = mix( col, vec3( 0.11, 0.14, 0.22 ), smoothstep( 1.0 * pxMm, 0.25 * pxMm, min( gFine.x, gFine.y ) ) * 0.35 );
			col = mix( col, vec3( 0.18, 0.23, 0.35 ), smoothstep( 1.2 * pxMm, 0.30 * pxMm, min( gMajor.x, gMajor.y ) ) * 0.55 );
		}

		col = mix( col, vec3( 0.24, 0.32, 0.46 ), smoothstep( 1.3 * pxMm, 0.35 * pxMm, abs( yMm ) ) * 0.65 );

		for ( int g = 0; g < groupCount && g < 16; ++g ) {
			gpuGroup_t grp = groups[ g ];
			if ( xMm >= grp.startZ && xMm <= grp.endZ ) {
				float stripMask = smoothstep( 2.8 * pxMm, 1.4 * pxMm, abs( yMm ) );
				col = mix( col, getGroupColor( grp.groupIdx ), stripMask * 0.96 );
			}
		}

		if ( yMm >= -1.5 * pxMm ) {
			const float invTerm = ( 1.0 / ( 0.48613 * 0.48613 ) ) - ( 1.0 / ( 0.65627 * 0.65627 ) );
			for ( int i = 0; i + 1 < ifaceCount && i < 32; ++i ) {
				gpuInterface_t itf = interfaces[ i ];
				if ( ( itf.interfaceCode == 1 || itf.interfaceCode == 3 ) && isInsideElementTop( pMm, itf, interfaces[ i + 1 ] ) ) {
					float ndD = itf.backCauchyA + itf.backCauchyB / ( 0.58756 * 0.58756 );
					float vd = ( itf.backCauchyB > 1e-7 ) ? ( ( ndD - 1.0 ) / ( itf.backCauchyB * invTerm ) ) : 89.3;
					vec3 gTint = evalGlassDiagramColor( ndD, vd );
					float rimHi = smoothstep( 0.35, 1.0, pMm.y / max( 1.0, max( itf.semiAperture, interfaces[ i + 1 ].semiAperture ) ) );
					bool isHov = ( int( round( hoverMeta.x ) ) == i );
					vec3 vividTint = clamp( gTint * 1.12, 0.0, 1.0 );
					col = mix( col, isHov ? mix( vividTint, vec3( 1.0 ), 0.22 ) : vividTint, isHov ? ( 0.80 + 0.14 * rimHi ) : ( 0.58 + 0.20 * rimHi ) );
					pickElemId = uint( i + 1 );
				}
			}

			float dArc = 1e9, dEdge = 1e9, dStop = 1e9, dRay = 1e9;
			for ( int i = 0; i < ifaceCount && i < 32; ++i ) {
				gpuInterface_t itf = interfaces[ i ];
				if ( itf.interfaceCode == 0 ) {
					float outY = itf.semiAperture + 0.33 * max( 1.0, systemMeta.y );
					dStop = min( dStop, sdSegment( pMm, vec2( itf.axisPos, itf.semiAperture ), vec2( itf.axisPos, outY ) ) );
				} else {
					dArc = min( dArc, sdOpticalArcTop( pMm, itf ) );
				}
				if ( ( itf.interfaceCode == 1 || itf.interfaceCode == 3 ) && ( i + 1 < ifaceCount ) ) {
					dEdge = min( dEdge, sdBarrelEdgeTop( pMm, getRimPoint( itf ), getRimPoint( interfaces[ i + 1 ] ) ) );
				}
			}

			for ( int r = 0; r + 1 < rayCount && r < 35; ++r ) {
				dRay = min( dRay, sdSegment( pMm, rayPoints[ r ].xy, rayPoints[ r + 1 ].xy ) );
			}

			float filmX = systemMeta.x, filmH = systemMeta.z, capW = max( 1.5, filmX * 0.025 );
			float dFilm = min( sdSegment( pMm, vec2( filmX, 0.0 ), vec2( filmX, filmH ) ), sdSegment( pMm, vec2( filmX - capW, filmH ), vec2( filmX + capW, filmH ) ) );

			col = mix( col, vec3( 0.86, 0.44, 0.22 ), smoothstep( 1.7 * pxMm, 0.40 * pxMm, dEdge ) * 0.90 );
			col = mix( col, vec3( 1.00, 0.62, 0.22 ), smoothstep( 1.9 * pxMm, 0.45 * pxMm, dArc ) * 0.95 );
			col = mix( col, vec3( 0.96, 0.20, 0.24 ), smoothstep( 2.1 * pxMm, 0.50 * pxMm, dStop ) * 0.98 );
			col = mix( col, vec3( 1.00, 0.78, 0.32 ), smoothstep( 1.9 * pxMm, 0.45 * pxMm, dFilm ) * 0.95 );
			col = mix( col, vec3( 1.00, 0.28, 0.22 ), smoothstep( 1.8 * pxMm, 0.40 * pxMm, dRay ) * 0.96 );
		}
	}

	// Band 2: Group Power [Diopters]
	float b2Top = axisPx + 24.0, b2Bot = b2Top + bandPx;
	if ( py >= b2Top && py <= b2Bot ) {
		float v = ( py - b2Top ) / bandPx;
		col = vec3( 0.036, 0.043, 0.070 );
		col = mix( col, vec3( 0.16, 0.22, 0.34 ), drawFineBarGrid( xMm, pxMm, v, bandPx, 6 ) );
		float midDistPx = abs( v - 0.5 ) * bandPx;
		col = mix( col, vec3( 0.42, 0.50, 0.66 ), smoothstep( 1.4, 0.3, midDistPx ) * 0.85 );

		float maxP = max( 1e-5, chartMeta.y );
		for ( int g = 0; g < groupCount && g < 16; ++g ) {
			gpuGroup_t grp = groups[ g ];
			if ( xMm >= grp.startZ && xMm <= grp.endZ ) {
				float normP = clamp( grp.power / maxP, -1.0, 1.0 );
				float barV = 0.5 - 0.31 * normP;
				float vMin = min( 0.5, barV );
				float vMax = max( 0.5, barV );
				if ( v >= vMin && v <= vMax ) {
					float absT = clamp( abs( v - 0.5 ) / 0.31, 0.0, 1.0 );
					vec3 gCol = getGroupColor( grp.groupIdx );
					col = mix( gCol * 0.55, min( vec3( 1.0 ), gCol * 1.15 ), absT );
				}
			}
		}
	}

	// Band 3: Refractive Index (per-group, per-graph normalized gradient)
	float b3Top = b2Bot + gapPx, b3Bot = b3Top + bandPx;
	if ( py >= b3Top && py <= b3Bot ) {
		float v = ( py - b3Top ) / bandPx;
		float hUp = 1.0 - v;
		col = vec3( 0.036, 0.043, 0.070 );
		col = mix( col, vec3( 0.16, 0.22, 0.34 ), drawFineBarGrid( xMm, pxMm, v, bandPx, 5 ) );
		float spanIor = max( 1e-4, iorAbbeRange.y - iorAbbeRange.x );
		for ( int i = 0; i + 1 < ifaceCount && i < 32; ++i ) {
			gpuInterface_t itf = interfaces[ i ];
			if ( itf.interfaceCode == 1 || itf.interfaceCode == 3 ) {
				float z0 = itf.axisPos, z1 = interfaces[ i + 1 ].axisPos;
				if ( xMm >= z0 && xMm <= z1 ) {
					float ndD = itf.backCauchyA + itf.backCauchyB / ( 0.58756 * 0.58756 );
					float barH = clamp( ( ndD - iorAbbeRange.x ) / spanIor, 0.08, 0.96 );
					if ( hUp <= barH ) {
						float midZ = 0.5 * ( z0 + z1 );
						float gz0 = z0;
						float gz1 = z1;
						for ( int g = 0; g < groupCount && g < 16; ++g ) {
							if ( midZ >= groups[ g ].startZ && midZ <= groups[ g ].endZ ) {
								gz0 = groups[ g ].startZ;
								gz1 = groups[ g ].endZ;
								break;
							}
						}
						float maxGrpH = barH;
						for ( int j = 0; j + 1 < ifaceCount && j < 32; ++j ) {
							if ( interfaces[ j ].interfaceCode == 1 || interfaces[ j ].interfaceCode == 3 ) {
								float jMid = 0.5 * ( interfaces[ j ].axisPos + interfaces[ j + 1 ].axisPos );
								if ( jMid >= gz0 && jMid <= gz1 ) {
									float ndJ = interfaces[ j ].backCauchyA + interfaces[ j ].backCauchyB / ( 0.58756 * 0.58756 );
									maxGrpH = max( maxGrpH, clamp( ( ndJ - iorAbbeRange.x ) / spanIor, 0.08, 0.96 ) );
								}
							}
						}
						vec3 gTop = mix( evalGroupColorAtZ( midZ, groupCount ), vec3( 1.0 ), 0.22 );
						float gradT = clamp( hUp / maxGrpH, 0.0, 1.0 );
						col = mix( vec3( 0.03, 0.035, 0.055 ), gTop, gradT );
						if ( itf.interfaceCode == 3 ) {
							float seam = smoothstep( 1.15 * pxMm, 0.25 * pxMm, abs( xMm - z0 ) );
							col = mix( col, vec3( 0.04, 0.05, 0.08 ), seam * 0.65 );
						}
					}
				}
			}
		}
	}

	// Band 4: Abbe Number (per-group, per-graph normalized gradient)
	float b4Top = b3Bot + gapPx, b4Bot = b4Top + bandPx;
	if ( py >= b4Top && py <= b4Bot ) {
		float v = ( py - b4Top ) / bandPx;
		float hUp = 1.0 - v;
		col = vec3( 0.036, 0.043, 0.070 );
		col = mix( col, vec3( 0.16, 0.22, 0.34 ), drawFineBarGrid( xMm, pxMm, v, bandPx, 5 ) );
		const float invTerm = ( 1.0 / ( 0.48613 * 0.48613 ) ) - ( 1.0 / ( 0.65627 * 0.65627 ) );
		float spanAbbe = max( 1e-3, iorAbbeRange.w - iorAbbeRange.z );
		for ( int i = 0; i + 1 < ifaceCount && i < 32; ++i ) {
			gpuInterface_t itf = interfaces[ i ];
			if ( itf.interfaceCode == 1 || itf.interfaceCode == 3 ) {
				float z0 = itf.axisPos, z1 = interfaces[ i + 1 ].axisPos;
				if ( xMm >= z0 && xMm <= z1 ) {
					float ndD = itf.backCauchyA + itf.backCauchyB / ( 0.58756 * 0.58756 );
					float vd = ( itf.backCauchyB > 1e-7 ) ? ( ( ndD - 1.0 ) / ( itf.backCauchyB * invTerm ) ) : 89.3;
					float barH = clamp( ( vd - iorAbbeRange.z ) / spanAbbe, 0.08, 0.96 );
					if ( hUp <= barH ) {
						float midZ = 0.5 * ( z0 + z1 );
						float gz0 = z0;
						float gz1 = z1;
						for ( int g = 0; g < groupCount && g < 16; ++g ) {
							if ( midZ >= groups[ g ].startZ && midZ <= groups[ g ].endZ ) {
								gz0 = groups[ g ].startZ;
								gz1 = groups[ g ].endZ;
								break;
							}
						}
						float maxGrpH = barH;
						for ( int j = 0; j + 1 < ifaceCount && j < 32; ++j ) {
							if ( interfaces[ j ].interfaceCode == 1 || interfaces[ j ].interfaceCode == 3 ) {
								float jMid = 0.5 * ( interfaces[ j ].axisPos + interfaces[ j + 1 ].axisPos );
								if ( jMid >= gz0 && jMid <= gz1 ) {
									float ndJ = interfaces[ j ].backCauchyA + interfaces[ j ].backCauchyB / ( 0.58756 * 0.58756 );
									float vdJ = ( interfaces[ j ].backCauchyB > 1e-7 ) ? ( ( ndJ - 1.0 ) / ( interfaces[ j ].backCauchyB * invTerm ) ) : 89.3;
									maxGrpH = max( maxGrpH, clamp( ( vdJ - iorAbbeRange.z ) / spanAbbe, 0.08, 0.96 ) );
								}
							}
						}
						vec3 gTop = mix( evalGroupColorAtZ( midZ, groupCount ), vec3( 1.0 ), 0.22 );
						float gradT = clamp( hUp / maxGrpH, 0.0, 1.0 );
						col = mix( vec3( 0.03, 0.035, 0.055 ), gTop, gradT );
						if ( itf.interfaceCode == 3 ) {
							float seam = smoothstep( 1.15 * pxMm, 0.25 * pxMm, abs( xMm - z0 ) );
							col = mix( col, vec3( 0.04, 0.05, 0.08 ), seam * 0.65 );
						}
					}
				}
			}
		}
	}

	// Chart border rules
	float dBdr = min( min( abs( py - sep1Py ), abs( py - b2Top ) ), min( min( abs( py - b2Bot ), abs( py - b3Top ) ), min( min( abs( py - b3Bot ), abs( py - b4Top ) ), abs( py - b4Bot ) ) ) );
	col = mix( col, vec3( 0.28, 0.35, 0.50 ), smoothstep( 1.2, 0.3, dBdr ) * 0.85 );

	// Per-bar color-coded Diopter badges above positive bars or below negative bars
	float maxP = max( 1e-5, chartMeta.y );
	for ( int g = 0; g < groupCount && g < 16; ++g ) {
		gpuGroup_t grp = groups[ g ];
		float midZ = 0.5 * ( grp.startZ + grp.endZ );
		float midPxX = ( midZ - fitBounds.x ) / pxMm;
		float normP = clamp( grp.power / maxP, -1.0, 1.0 );
		float barEdgeY = b2Top + ( 0.5 - 0.31 * normP ) * bandPx;
		float badgeY = ( normP >= 0.0 ) ? max( b2Top + 2.0, barEdgeY - 14.0 ) : min( b2Bot - 13.0, barEdgeY + 3.0 );
		vec3 gCol = mix( getGroupColor( grp.groupIdx ), vec3( 1.0 ), 0.32 );
		col = drawSignedNumberBadge( col, fragPx, vec2( midPxX, badgeY ), grp.power * 1000.0, gCol );
	}

	// Header title boxes slightly above each graph
	col = drawHeaderTag( col, fragPx, vec2( 6.0, b2Top - 15.0 ), 0, vec3( 0.92, 0.85, 0.72 ) );
	col = drawHeaderTag( col, fragPx, vec2( 6.0, b3Top - 15.0 ), 1, vec3( 1.00, 0.78, 0.52 ) );
	col = drawHeaderTag( col, fragPx, vec2( 6.0, b4Top - 15.0 ), 2, vec3( 1.00, 0.88, 0.56 ) );

	// Integrated extreme value badges for Index and Abbe
	col = drawNumberBadge( col, fragPx, vec2( 4.0, b3Top + 3.0 ), iorAbbeRange.y, 3, vec3( 1.00, 0.80, 0.54 ) );
	col = drawNumberBadge( col, fragPx, vec2( 4.0, b3Bot - 14.0 ), iorAbbeRange.x, 3, vec3( 1.00, 0.80, 0.54 ) );
	col = drawNumberBadge( col, fragPx, vec2( 4.0, b4Top + 3.0 ), iorAbbeRange.w, 1, vec3( 1.00, 0.90, 0.58 ) );
	col = drawNumberBadge( col, fragPx, vec2( 4.0, b4Bot - 14.0 ), iorAbbeRange.z, 1, vec3( 1.00, 0.90, 0.58 ) );

	outColor = vec4( col, 1.0 );
	outPickId = pickElemId;
}
