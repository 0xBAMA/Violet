#version 460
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

layout( set = 1, binding = 0 ) uniform CrossSectionParams {
	vec4 fitBounds;	 // x = minX, y = maxX, z = halfY, w = numInterfaces
	vec4 systemMeta; // x = totalThick, y = maxSemiAp, z = filmHalfH, w = paneHeightPx
	gpuInterface_t interfaces[ 32 ];
};

layout( location = 0 ) out vec4 outColor;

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

float sdOpticalArc( vec2 p, gpuInterface_t itf ) {
	if ( abs( itf.radius ) < 1e-4 ) return sdSegment( p, vec2( itf.axisPos, -itf.semiAperture ), vec2( itf.axisPos, itf.semiAperture ) );
	float absR = abs( itf.radius );
	float sgnR = sign( itf.radius );
	vec2 c = vec2( itf.axisPos + itf.radius, 0.0 );
	vec2 rel = p - c;
	float len = length( rel );
	vec2 dir = vec2( -sgnR, 0.0 );
	if ( len > 1e-6 && dot( rel / len, dir ) >= itf.cosTerm ) return abs( len - absR );
	vec2 rim = getRimPoint( itf );
	return min( length( p - rim ), length( p - vec2( rim.x, -rim.y ) ) );
}

float sdBarrelEdge( vec2 p, vec2 a, vec2 b ) {
	vec2 pMir = vec2( p.x, abs( p.y ) );
	if ( abs( a.y - b.y ) < 1e-3 ) return sdSegment( pMir, a, b );
	vec2 corner = vec2( ( a.y > b.y ) ? b.x : a.x, max( a.y, b.y ) );
	return min( sdSegment( pMir, a, corner ), sdSegment( pMir, corner, b ) );
}

void main() {
	float spanX = max( 1.0, fitBounds.y - fitBounds.x );
	float halfY = max( 1.0, fitBounds.z );
	float resY = max( 1.0, systemMeta.w );
	float resX = resY * ( spanX / ( 2.0 * halfY ) );
	vec2 uv = gl_FragCoord.xy / vec2( resX, resY );
	vec3 col = vec3( 0.045, 0.052, 0.082 );
	vec2 pMm = vec2( mix( fitBounds.x, fitBounds.y, uv.x ), ( uv.y - 0.5 ) * 2.0 * halfY );
	float pxMm = ( 2.0 * halfY ) / resY;

	vec2 g = abs( fract( pMm / 10.0 + 0.5 ) - 0.5 ) * 10.0;
	col = mix( col, vec3( 0.14, 0.18, 0.28 ), smoothstep( 1.1 * pxMm, 0.2 * pxMm, min( g.x, g.y ) ) * 0.45 );
	col = mix( col, vec3( 0.25, 0.38, 0.55 ), smoothstep( 1.4 * pxMm, 0.3 * pxMm, abs( pMm.y ) ) * 0.65 );

	float dArc = 1e9, dEdge = 1e9, dStop = 1e9;
	int count = int( fitBounds.w + 0.5 );
	for ( int i = 0; i < count && i < 32; ++i ) {
		gpuInterface_t itf = interfaces[ i ];
		if ( itf.interfaceCode == 0 ) {
			float outY = itf.semiAperture + 0.33 * max( 1.0, systemMeta.y );
			dStop = min( dStop, sdSegment( vec2( pMm.x, abs( pMm.y ) ), vec2( itf.axisPos, itf.semiAperture ), vec2( itf.axisPos, outY ) ) );
		} else {
			dArc = min( dArc, sdOpticalArc( pMm, itf ) );
		}
		if ( ( itf.interfaceCode == 1 || itf.interfaceCode == 3 ) && ( i + 1 < count ) ) {
			dEdge = min( dEdge, sdBarrelEdge( pMm, getRimPoint( itf ), getRimPoint( interfaces[ i + 1 ] ) ) );
		}
	}

	float filmX = systemMeta.x, filmH = systemMeta.z, capW = max( 1.5, filmX * 0.025 );
	float dFilm = min( sdSegment( pMm, vec2( filmX, -filmH ), vec2( filmX, filmH ) ), sdSegment( vec2( pMm.x, abs( pMm.y ) ), vec2( filmX - capW, filmH ), vec2( filmX + capW, filmH ) ) );

	col = mix( col, vec3( 0.52, 0.68, 0.88 ), smoothstep( 1.7 * pxMm, 0.4 * pxMm, dEdge ) * 0.90 );
	col = mix( col, vec3( 0.30, 0.86, 0.98 ), smoothstep( 1.9 * pxMm, 0.45 * pxMm, dArc ) * 0.95 );
	col = mix( col, vec3( 0.96, 0.24, 0.30 ), smoothstep( 2.1 * pxMm, 0.50 * pxMm, dStop ) * 0.98 );
	col = mix( col, vec3( 0.98, 0.55, 0.22 ), smoothstep( 1.9 * pxMm, 0.45 * pxMm, dFilm ) * 0.95 );
	outColor = vec4( col, 1.0 );
}
