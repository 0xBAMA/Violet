#version 460
#extension GL_EXT_samplerless_texture_functions : require
#include "XYZSpectrum.h"
#include "bindlessTypes.h"
#include "random.glsl"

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
layout( set = 1, binding = 0 ) uniform SimParams {
	vec4 simMeta;
	vec4 lensMeta;
	vec4 renderMeta;
	uvec4 fontMeta;
	gpuInterface_t interfaces[ 32 ];
};
layout( location = 0 ) out vec4 outColor;

float sampleCp437( uint ch, vec2 localUV ) {
	if ( fontMeta.x == 0xFFFFFFFFu || localUV.x < 0.0 || localUV.y < 0.0 || localUV.x >= 1.0 || localUV.y >= 1.0 ) return 0.0;
	ivec2 px = ivec2( int( ch & 15u ), int( ch >> 4u ) ) * ivec2( 8, 16 ) + ivec2( floor( localUV * vec2( 8.0, 16.0 ) ) );
	return texelFetch( globalTextures[ nonuniformEXT( fontMeta.x ) ], px, 0 ).r;
}
float drawLabel2( vec2 uv, vec2 pos, vec2 chSz, uint c0, uint c1 ) {
	float m = sampleCp437( c0, ( uv - pos ) / chSz );
	if ( c1 > 0u ) m = max( m, sampleCp437( c1, ( uv - ( pos + vec2( chSz.x * 0.90, 0.0 ) ) ) / chSz ) );
	return m;
}
float drawStr( vec2 uv, vec2 pos, vec2 chSz, uint[ 28 ] chars, int len ) {
	float m = 0.0;
	for ( int i = 0; i < len; ++i )
		if ( chars[ i ] > 32u ) m = max( m, sampleCp437( chars[ i ], ( uv - ( pos + vec2( float( i ) * chSz.x * 0.92, 0.0 ) ) ) / chSz ) );
	return m;
}
float sdBox( vec2 p, vec2 b ) {
	vec2 d = abs( p ) - b;
	return length( max( d, 0.0 ) ) + min( max( d.x, d.y ), 0.0 );
}
float sdRotBox( vec2 p, vec2 c, vec2 b, float ang ) {
	vec2 d = p - c;
	float cs = cos( ang ), sn = sin( ang );
	return sdBox( vec2( cs * d.x + sn * d.y, -sn * d.x + cs * d.y ), b );
}
float sdTri( vec2 p, vec2 p0, vec2 p1, vec2 p2 ) {
	vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2, v0 = p - p0, v1 = p - p1, v2 = p - p2;
	vec2 pq0 = v0 - e0 * clamp( dot( v0, e0 ) / dot( e0, e0 ), 0.0, 1.0 ), pq1 = v1 - e1 * clamp( dot( v1, e1 ) / dot( e1, e1 ), 0.0, 1.0 ), pq2 = v2 - e2 * clamp( dot( v2, e2 ) / dot( e2, e2 ), 0.0, 1.0 );
	float s = sign( e0.x * e2.y - e0.y * e2.x );
	vec2 d = min( min( vec2( dot( pq0, pq0 ), s * ( v0.x * e0.y - v0.y * e0.x ) ), vec2( dot( pq1, pq1 ), s * ( v1.x * e1.y - v1.y * e1.x ) ) ), vec2( dot( pq2, pq2 ), s * ( v2.x * e2.y - v2.y * e2.x ) ) );
	return -sqrt( d.x ) * sign( d.y );
}
float inkFill( float sd ) {
	return smoothstep( 0.0016, -0.0016, sd );
}
float usafBars( vec2 p, float w, bool horiz ) {
	vec2 q = horiz ? p.yx : p;
	if ( abs( q.y ) > w * 2.5 ) return 0.0;
	float bar = min( abs( q.x ), abs( abs( q.x ) - w * 2.0 ) );
	return smoothstep( w * 0.54, w * 0.46, bar );
}
float evalUsaf1951( vec2 uv ) {
	if ( abs( uv.x ) > 0.42 || abs( uv.y ) > 0.56 ) return 0.02;
	const float wBase = 0.0178;
	float wht = inkFill( sdBox( uv - vec2( 0.050, -0.174 ), vec2( wBase * 4.05 ) ) );
	// Outer Left Column: Group -2, Elements 2..6 (flush-left horizontal bars at x = -0.272)
	wht = max( wht, drawLabel2( uv, vec2( -0.192, -0.322 ), vec2( 0.024, 0.042 ), 45u, 50u ) );
	for ( int e = 0; e < 5; ++e ) {
		float w = wBase * pow( 2.0, -float( e + 1 ) / 6.0 );
		float y = -0.228 + float( e ) * 0.112;
		float xH = -0.272 + 2.5 * w;
		float xV = -0.272 + 5.0 * w + max( 0.016, 2.0 * w ) + 2.5 * w;
		wht = max( wht, usafBars( uv - vec2( xH, y ), w, true ) );
		wht = max( wht, usafBars( uv - vec2( xV, y ), w, false ) );
		wht = max( wht, drawLabel2( uv, vec2( -0.314, y - 0.016 ), vec2( 0.019, 0.034 ), uint( 50 + e ), 0u ) );
	}
	// Outer Right Column: Group -1, Elements 1..6 (flush-right horizontal bars at x = 0.272)
	wht = max( wht, drawLabel2( uv, vec2( 0.192, -0.322 ), vec2( 0.024, 0.042 ), 45u, 49u ) );
	for ( int e = 0; e < 6; ++e ) {
		float w = ( wBase * 0.5 ) * pow( 2.0, -float( e ) / 6.0 );
		float y = -0.238 + float( e ) * 0.062;
		float xH = 0.272 - 2.5 * w;
		float xV = 0.272 - 5.0 * w - max( 0.011, 1.9 * w ) - 2.5 * w;
		wht = max( wht, usafBars( uv - vec2( xV, y ), w, false ) );
		wht = max( wht, usafBars( uv - vec2( xH, y ), w, true ) );
		wht = max( wht, drawLabel2( uv, vec2( 0.286, y - 0.013 ), vec2( 0.016, 0.028 ), uint( 49 + e ), 0u ) );
	}
	// Bottom-Right: Group -2, Element 1 (flush-right at x = 0.272, -2 tucked above 1)
	wht = max( wht, usafBars( uv - vec2( 0.272 - 7.5 * wBase - 0.022, 0.244 ), wBase, false ) );
	wht = max( wht, usafBars( uv - vec2( 0.272 - 2.5 * wBase, 0.244 ), wBase, true ) );
	wht = max( wht, drawLabel2( uv, vec2( 0.258, 0.146 ), vec2( 0.023, 0.040 ), 45u, 50u ) );
	wht = max( wht, drawLabel2( uv, vec2( 0.286, 0.228 ), vec2( 0.017, 0.030 ), 49u, 0u ) );
	// Iterative self-similar spiral core (Groups 0..7, 0.25x scale per octave)
	const float w0 = wBase * 0.25;
	wht = max( wht, drawLabel2( uv, vec2( -0.070, 0.044 ), vec2( 0.010, 0.017 ), 48u, 0u ) );
	wht = max( wht, drawLabel2( uv, vec2( -0.068, 0.066 ), vec2( 0.010, 0.017 ), 49u, 0u ) );
	wht = max( wht, drawLabel2( uv, vec2( -0.036, -0.088 ), vec2( 0.010, 0.017 ), 49u, 0u ) );
	wht = max( wht, drawLabel2( uv, vec2( 0.062, -0.088 ), vec2( 0.010, 0.017 ), 48u, 0u ) );
	for ( int e = 1; e < 6; ++e ) {
		float w = w0 * pow( 2.0, -float( e ) / 6.0 );
		float y = -0.064 + float( e - 1 ) * 0.028;
		float xH = 0.088 - 2.5 * w;
		float xV = 0.088 - 5.0 * w - max( 0.004, 1.9 * w ) - 2.5 * w;
		wht = max( wht, usafBars( uv - vec2( xV, y ), w, false ) );
		wht = max( wht, usafBars( uv - vec2( xH, y ), w, true ) );
		wht = max( wht, drawLabel2( uv, vec2( 0.094, y - 0.006 ), vec2( 0.009, 0.015 ), uint( 49 + e ), 0u ) );
	}
	vec2 piv = vec2( 0.018, -0.006 );
	for ( int oct = 0; oct < 4; ++oct ) {
		float sc = pow( 0.25, float( oct ) );
		vec2 org = piv + vec2( -0.070, -0.058 ) * sc;
		wht = max( wht, inkFill( sdBox( uv - ( org + vec2( 0.064, 0.014 ) * sc ), vec2( w0 * 2.0 * sc ) ) ) );
		for ( int e = 0; e < 6; ++e ) {
			float w = ( w0 * 0.5 ) * sc * pow( 2.0, -float( e ) / 6.0 );
			float y = float( e ) * 0.019 * sc;
			wht = max( wht, usafBars( uv - ( org + vec2( 2.5 * w, y ) ), w, true ) );
			wht = max( wht, usafBars( uv - ( org + vec2( 5.0 * w + max( 0.003 * sc, 1.9 * w ) + 2.5 * w, y ) ), w, false ) );
		}
		wht = max( wht, usafBars( uv - ( org + vec2( 0.006 * sc, 0.130 * sc ) ), w0 * sc, true ) );
		wht = max( wht, usafBars( uv - ( org + vec2( 0.038 * sc, 0.130 * sc ) ), w0 * sc, false ) );
		if ( oct < 3 ) {
			for ( int e = 1; e < 6; ++e ) {
				float w = ( w0 * 0.25 ) * sc * pow( 2.0, -float( e ) / 6.0 );
				float y = float( e - 1 ) * 0.013 * sc;
				float xH = ( 0.088 - 2.5 * ( w / sc ) ) * sc;
				float xV = xH - 5.0 * w - max( 0.002 * sc, 1.9 * w );
				wht = max( wht, usafBars( uv - ( org + vec2( xV, ( 0.038 * sc ) + y ) ), w, false ) );
				wht = max( wht, usafBars( uv - ( org + vec2( xH, ( 0.038 * sc ) + y ) ), w, true ) );
			}
		}
	}
	uint[ 28 ] topT = uint[ 28 ]( 82, 69, 83, 79, 76, 86, 73, 78, 71, 32, 80, 79, 87, 69, 82, 32, 84, 69, 83, 84, 32, 84, 65, 82, 71, 69, 84, 0 );
	uint[ 28 ] botL = uint[ 28 ]( 85, 83, 65, 70, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 );
	uint[ 28 ] botR = uint[ 28 ]( 49, 57, 53, 49, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 );
	wht = max( wht, drawStr( uv, vec2( -0.295, -0.375 ), vec2( 0.023, 0.038 ), topT, 27 ) );
	wht = max( wht, drawStr( uv, vec2( -0.115, 0.355 ), vec2( 0.024, 0.042 ), botL, 4 ) );
	wht = max( wht, inkFill( length( uv - vec2( -0.006, 0.376 ) ) - 0.0055 ) );
	wht = max( wht, drawStr( uv, vec2( 0.015, 0.355 ), vec2( 0.024, 0.042 ), botR, 4 ) );
	return mix( 0.03, 0.96, clamp( wht, 0.0, 1.0 ) );
}
float evalWedge( vec2 p, float len, float w0, float w1, float cycles ) {
	if ( p.y < 0.0 || p.y > len ) return 0.0;
	float t = p.y / len;
	float hw = ( w0 * w1 ) / mix( w1, w0, t );
	return ( abs( p.x ) <= hw ) ? smoothstep( -0.15, 0.15, cos( ( p.x / hw ) * cycles * 3.14159265 ) ) : 0.0;
}
float evalIso12233( vec2 uv ) {
	if ( abs( uv.x ) > 0.78 || abs( uv.y ) > 0.50 ) return 0.04;
	vec2 cs = vec2( 0.0105, 0.019 );
	float val = mix( 0.96, 0.03, inkFill( abs( sdBox( uv, vec2( 0.776, 0.496 ) ) ) - 0.0022 ) );
	if ( abs( uv.y ) > 0.452 ) {
		val = 0.03;
		if ( uv.y < -0.452 && abs( uv.x ) < 0.255 && abs( uv.y + 0.483 ) < 0.012 ) {
			uint[ 28 ] h1 = uint[ 28 ]( 86, 65, 76, 85, 69, 83, 32, 73, 78, 32, 49, 48, 48, 88, 32, 76, 73, 78, 69, 83, 32, 80, 69, 82, 32, 0, 0, 0 );
			uint[ 28 ] h2 = uint[ 28 ]( 80, 73, 67, 84, 85, 82, 69, 32, 72, 69, 73, 71, 72, 84, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 );
			float txt = max( drawStr( uv, vec2( -0.242, -0.492 ), vec2( 0.012, 0.019 ), h1, 25 ), drawStr( uv, vec2( 0.042, -0.492 ), vec2( 0.012, 0.019 ), h2, 14 ) );
			val = mix( 0.96, 0.03, txt );
		}
	}
	float ink = inkFill( sdRotBox( uv, vec2( 0.0, -0.405 ), vec2( 0.34, 0.0012 ), -0.025 ) );
	ink = max( ink, max( drawLabel2( uv, vec2( -0.178, -0.438 ), cs, 49u, 0u ), drawLabel2( uv, vec2( 0.168, -0.438 ), cs, 49u, 48u ) ) );
	for ( int k = 0; k < 10; ++k )
		ink = max( ink, inkFill( sdBox( uv - vec2( -0.150 + float( k ) * 0.032, -0.428 ), vec2( 0.012, 0.0045 * pow( 0.78, float( k ) ) ) ) ) );
	const float aspX[ 4 ] = float[ 4 ]( 0.500, 0.625, 0.692, 0.774 );
	for ( int sx = -1; sx <= 1; sx += 2 ) {
		for ( int sy = -1; sy <= 1; sy += 2 ) {
			vec2 s = vec2( float( sx ), float( sy ) );
			if ( sy < 0 ) ink = max( ink, inkFill( sdTri( uv, vec2( 0.0, -0.452 ), vec2( -0.014, -0.474 ), vec2( 0.014, -0.474 ) ) ) );
			if ( sy > 0 ) ink = max( ink, inkFill( sdTri( uv, vec2( s.x * 0.774, 0.0 ), vec2( s.x * 0.748, -0.014 ), vec2( s.x * 0.748, 0.014 ) ) ) );
			for ( int a = 0; a < 4; ++a ) {
				float px = s.x * aspX[ a ], y0 = s.y * 0.452, yTip = s.y * 0.422, yTop = s.y * 0.392;
				ink = max( ink, inkFill( min( sdBox( uv - vec2( px, ( y0 + yTop ) * 0.5 ), vec2( 0.0025, 0.030 ) ), sdTri( uv, vec2( px, ( y0 + yTip ) * 0.5 ), vec2( px - s.x * 0.034, y0 ), vec2( px - s.x * 0.034, yTip ) ) ) ) );
				if ( a != 2 ) val = mix( val, 0.96, inkFill( sdTri( uv, vec2( px, y0 ), vec2( px - 0.013, s.y * 0.482 ), vec2( px + 0.013, s.y * 0.482 ) ) ) );
				vec2 lp = vec2( px - ( sx < 0 ? -0.005 : ( a == 3 ? 0.039 : 0.031 ) ), sy < 0 ? -0.418 : 0.397 );
				uint c0 = ( a == 0 || a == 3 ) ? 49u : ( a == 1 ? 52u : 51u );
				uint c1 = ( a == 3 ) ? 54u : 58u;
				uint c2 = ( a == 0 ) ? 49u : ( a == 1 ? 51u : ( a == 2 ? 50u : 58u ) );
				ink = max( ink, sampleCp437( c0, ( uv - lp ) / cs ) );
				ink = max( ink, sampleCp437( c1, ( uv - ( lp + vec2( cs.x * 0.85, 0.0 ) ) ) / cs ) );
				ink = max( ink, sampleCp437( c2, ( uv - ( lp + vec2( cs.x * 1.70, 0.0 ) ) ) / cs ) );
				if ( a == 3 ) ink = max( ink, sampleCp437( 57u, ( uv - ( lp + vec2( cs.x * 2.55, 0.0 ) ) ) / cs ) );
			}
			// Low-contrast grey slanted square + high-contrast black tilted square + 4-way mini wedge cross
			vec2 gC = s * vec2( 0.592, 0.348 );
			if ( inkFill( sdBox( uv - gC, vec2( 0.038 ) ) ) > 0.5 ) val = mix( 0.56, 0.22, inkFill( sdRotBox( uv, gC, vec2( 0.025 ), 0.087 ) ) );
			ink = max( ink, inkFill( sdRotBox( uv, s * vec2( 0.712, 0.348 ), vec2( 0.028 ), -0.087 ) ) );
			vec2 wC = s * vec2( 0.665, 0.215 );
			ink = max( ink, max( evalWedge( vec2( uv.x - wC.x, uv.y - wC.y - 0.008 ), 0.056, 0.004, 0.011, 8.0 ), evalWedge( vec2( uv.x - wC.x, wC.y - 0.008 - uv.y ), 0.056, 0.004, 0.011, 8.0 ) ) );
			ink = max( ink, max( evalWedge( vec2( uv.y - wC.y, uv.x - wC.x - 0.008 ), 0.056, 0.004, 0.011, 8.0 ), evalWedge( vec2( uv.y - wC.y, wC.x - 0.008 - uv.x ), 0.056, 0.004, 0.011, 8.0 ) ) );
			ink = max( ink, inkFill( abs( sdBox( uv - wC, vec2( 0.007 ) ) ) - 0.002 ) );
			vec2 mCs = vec2( 0.0075, 0.0135 );
			for ( int m = 0; m < 4; ++m ) {
				float dOff = 0.016 + float( m ) * 0.014;
				uint vA = uint( 9 - m ), vB = uint( 18 - m * 2 );
				ink = max( ink, drawLabel2( uv, wC + vec2( -0.022, dOff - 0.006 ), mCs, 48u + vA, 0u ) );
				ink = max( ink, drawLabel2( uv, wC + vec2( -0.026, -dOff - 0.006 ), mCs, 49u, 48u + ( vB - 10u ) ) );
				ink = max( ink, drawLabel2( uv, wC + vec2( -dOff - 0.004, 0.013 ), mCs, 48u + vA, 0u ) );
				ink = max( ink, drawLabel2( uv, wC + vec2( dOff - 0.006, -0.024 ), mCs, 49u, 48u + ( vB - 10u ) ) );
			}
		}
		vec2 hp = vec2( abs( uv.x ) - 0.665, uv.y );
		ink = max( ink, inkFill( min( min( sdRotBox( hp, vec2( -0.034, 0.0 ), vec2( 0.012, 0.084 ), 0.087 ), sdRotBox( hp, vec2( 0.034, 0.0 ), vec2( 0.012, 0.084 ), 0.087 ) ), sdRotBox( hp, vec2( 0.0, 0.0 ), vec2( 0.034, 0.014 ), 0.087 ) ) ) );
	}
	// Orthogonal vertical frequency ramps: Left = 12..30 (100x LW/PH), Right = 1..10 (100..1000 LW/PH)
	for ( int side = -1; side <= 1; side += 2 ) {
		float xBar = float( side ) * 0.488;
		if ( abs( uv.x - xBar ) < 0.022 && abs( uv.y ) < 0.36 ) {
			float u = ( uv.y + 0.36 ) / 0.072;
			int idx = clamp( int( floor( u ) ), 0, 9 );
			float cell = fract( u );
			if ( cell > 0.86 ) {
				ink = 1.0;
			} else {
				float lwPh = ( side < 0 ) ? ( 12.0 + float( idx ) * 2.0 ) : float( idx + 1 );
				float yTilt = uv.y + ( uv.x - xBar ) * 0.16;
				float freqScale = ( side < 0 ) ? 140.0 : 190.0;
				val = mix( val, ( side < 0 ) ? 0.52 : 0.03, smoothstep( -0.15, 0.15, cos( ( yTilt + 0.36 ) * lwPh * freqScale ) ) );
			}
		}
		ink = max( ink, inkFill( sdBox( uv - vec2( float( side ) * 0.456, 0.0 ), vec2( 0.0018, 0.36 ) ) ) );
	}
	for ( int i = 0; i < 10; ++i ) {
		float y = -0.335 + float( i ) * 0.072;
		uint vL = uint( 12 + i * 2 ), vR = uint( i + 1 );
		ink = max( ink, drawLabel2( uv, vec2( -0.534, y ), cs, uint( 48u + vL / 10u ), uint( 48u + vL % 10u ) ) );
		ink = max( ink, drawLabel2( uv, vec2( 0.518, y ), cs, vR == 10u ? 49u : ( 48u + vR ), vR == 10u ? 48u : 0u ) );
	}
	// Vertical & horizontal slanted bars framed by outward corner L brackets and T markers
	ink = max( ink, inkFill( sdRotBox( uv, vec2( 0.006, -0.220 ), vec2( 0.022, 0.138 ), 0.087 ) ) );
	ink = max( ink, inkFill( sdRotBox( uv, vec2( -0.006, 0.155 ), vec2( 0.148, 0.020 ), -0.087 ) ) );
	for ( int bx = -1; bx <= 1; bx += 2 )
		for ( int by = -1; by <= 1; by += 2 ) {
			float sx = float( bx ), sy = float( by ), t = 0.0022, arm = 0.011;
			vec2 cV = vec2( sx * 0.056, -0.220 + sy * 0.140 ), cH = vec2( -0.006 + sx * 0.154, 0.155 + sy * 0.044 );
			ink = max( ink, inkFill( min( sdBox( uv - ( cV + vec2( sx * ( arm - t ), 0.0 ) ), vec2( arm, t ) ), sdBox( uv - ( cV + vec2( 0.0, sy * ( arm - t ) ) ), vec2( t, arm ) ) ) ) );
			ink = max( ink, inkFill( min( sdBox( uv - ( cH + vec2( sx * ( arm - t ), 0.0 ) ), vec2( arm, t ) ), sdBox( uv - ( cH + vec2( 0.0, sy * ( arm - t ) ) ), vec2( t, arm ) ) ) ) );
		}
	ink = max( ink, inkFill( min( sdBox( uv - vec2( 0.016, -0.378 ), vec2( 0.011, 0.0022 ) ), sdBox( uv - vec2( 0.016, -0.371 ), vec2( 0.0022, 0.007 ) ) ) ) );
	ink = max( ink, inkFill( min( sdBox( uv - vec2( -0.004, -0.072 ), vec2( 0.011, 0.0022 ) ), sdBox( uv - vec2( -0.004, -0.079 ), vec2( 0.0022, 0.007 ) ) ) ) );
	ink = max( ink, inkFill( min( sdBox( uv - vec2( -0.175, 0.142 ), vec2( 0.0022, 0.011 ) ), sdBox( uv - vec2( -0.168, 0.142 ), vec2( 0.007, 0.0022 ) ) ) ) );
	ink = max( ink, inkFill( min( sdBox( uv - vec2( 0.162, 0.168 ), vec2( 0.0022, 0.011 ) ), sdBox( uv - vec2( 0.155, 0.168 ), vec2( 0.007, 0.0022 ) ) ) ) );
	// 6 Central hyperbolic wedges (upper-right horn wide at top-right -> narrow tip toward center)
	ink = max( ink, evalWedge( vec2( uv.x + 0.122, uv.y + 0.335 ), 0.25, 0.032, 0.0052, 8.0 ) );
	ink = max( ink, evalWedge( vec2( uv.x - 0.122, -0.085 - uv.y ), 0.25, 0.016, 0.0028, 8.0 ) );
	ink = max( ink, evalWedge( vec2( uv.y - 0.012, uv.x + 0.395 ), 0.31, 0.032, 0.0060, 8.0 ) );
	ink = max( ink, evalWedge( vec2( uv.y - 0.012, 0.395 - uv.x ), 0.31, 0.015, 0.0028, 8.0 ) );
	vec2 dL = uv - vec2( -0.365, -0.345 );
	ink = max( ink, evalWedge( vec2( -0.7071 * dL.x + 0.7071 * dL.y, 0.7071 * dL.x + 0.7071 * dL.y ), 0.125, 0.015, 0.0060, 8.0 ) );
	vec2 dR = uv - vec2( 0.365, -0.345 );
	ink = max( ink, evalWedge( vec2( -0.7071 * dR.x - 0.7071 * dR.y, -0.7071 * dR.x + 0.7071 * dR.y ), 0.125, 0.015, 0.0060, 8.0 ) );
	for ( int i = 0; i < 6; ++i ) {
		float y = -0.335 + float( i ) * 0.050;
		ink = max( ink, inkFill( sdBox( uv - vec2( -0.166, y ), vec2( 0.009, 0.0018 ) ) ) );
		ink = max( ink, drawLabel2( uv, vec2( -0.192, y - 0.010 ), cs, uint( 49 + i ), 0u ) );
	}
	for ( int i = 0; i < 8; ++i ) {
		float y = -0.335 + float( i ) * 0.0357;
		uint v = uint( 12 + i * 4 );
		ink = max( ink, inkFill( sdBox( uv - vec2( 0.158, y ), vec2( 0.009, 0.0018 ) ) ) );
		ink = max( ink, drawLabel2( uv, vec2( 0.172, y - 0.010 ), cs, uint( 48u + v / 10u ), uint( 48u + v % 10u ) ) );
	}
	for ( int i = 0; i < 7; ++i ) {
		float xL = -0.385 + float( i ) * 0.049, xR = 0.082 + float( i ) * 0.049;
		uint vL = uint( 6 + i * 2 ), vR = uint( 36 - i * 4 );
		ink = max( ink, inkFill( sdBox( uv - vec2( xL, 0.056 ), vec2( 0.0018, 0.010 ) ) ) );
		ink = max( ink, drawLabel2( uv, vec2( xL - 0.007, 0.072 ), cs, vL >= 10u ? 49u : ( 48u + vL ), vL >= 10u ? ( 48u + vL - 10u ) : 0u ) );
		ink = max( ink, inkFill( sdBox( uv - vec2( xR, 0.056 ), vec2( 0.0018, 0.010 ) ) ) );
		ink = max( ink, drawLabel2( uv, vec2( xR - 0.008, 0.072 ), cs, uint( 48u + vR / 10u ), uint( 48u + vR % 10u ) ) );
	}
	// Diagonal wedge tick marks + labels (6..9 upper-left, 12..18 upper-right)
	for ( int i = 0; i < 4; ++i ) {
		float t = float( i ) / 3.0;
		vec2 pL = vec2( -0.365, -0.345 ) + vec2( 0.7071, 0.7071 ) * ( t * 0.125 ) + vec2( 0.7071, -0.7071 ) * 0.022;
		ink = max( ink, inkFill( sdRotBox( uv, pL, vec2( 0.009, 0.0018 ), -0.785398 ) ) );
		ink = max( ink, drawLabel2( uv, pL + vec2( 0.008, -0.024 ), cs, uint( 54 + i ), 0u ) );
		vec2 pR = vec2( 0.365, -0.345 ) + vec2( -0.7071, 0.7071 ) * ( t * 0.125 ) + vec2( -0.7071, -0.7071 ) * 0.022;
		ink = max( ink, inkFill( sdRotBox( uv, pR, vec2( 0.009, 0.0018 ), 0.785398 ) ) );
		uint vD = uint( 12 + i * 2 );
		ink = max( ink, drawLabel2( uv, pR + vec2( -0.026, -0.024 ), cs, 49u, 48u + ( vD - 10u ) ) );
	}
	// Two 36-spoke Siemens stars (upper-left & lower-right) + spoked wheel (lower-left) + grey-framed diamond (upper-right)
	for ( int st = 0; st < 2; ++st ) {
		vec2 sp = uv - ( ( st == 0 ) ? vec2( -0.355, -0.155 ) : vec2( 0.315, 0.175 ) );
		float sr = length( sp );
		if ( sr < 0.068 ) ink = max( ink, sr < 0.004 ? 1.0 : smoothstep( -0.15, 0.15, cos( 36.0 * atan( sp.y, sp.x ) ) ) );
	}
	vec2 wp = uv - vec2( -0.355, 0.175 );
	float wr = length( wp ), spA = mod( atan( wp.y, wp.x ) + 3.14159265, 0.78539816 ) - 0.39269908;
	ink = max( ink, inkFill( min( abs( wr - 0.068 ) - 0.0028, max( wr - 0.068, abs( spA ) * wr - 0.0020 ) ) ) );
	ink = max( ink, inkFill( sdRotBox( uv, vec2( 0.315, -0.205 ), vec2( 0.036 ), 0.785398 ) ) );
	if ( inkFill( sdBox( uv - vec2( 0.315, -0.105 ), vec2( 0.052 ) ) ) > 0.5 ) val = mix( 0.54, 0.22, inkFill( sdRotBox( uv, vec2( 0.315, -0.105 ), vec2( 0.036 ), 0.785398 ) ) );
	vec2 cp = uv - vec2( 0.0, 0.012 );
	if ( max( abs( cp.x ), abs( cp.y ) ) < 0.055 ) {
		float cr = length( cp ), u = cr / 0.049, cInk = 1.0;
		if ( u < 1.0 ) {
			bool fineHalf = ( cp.x - cp.y ) > 0.0;
			float phase = fineHalf ? ( 3.14159265 * ( 5.0 * u + 23.0 * u * u ) ) : ( 3.14159265 * ( 2.5 * u + 5.5 * u * u ) );
			cInk = smoothstep( -0.15, 0.15, -cos( phase ) );
			float diagDist = abs( cp.x - cp.y ) * 0.70710678;
			cInk = max( cInk, smoothstep( 0.0014, 0.0005, diagDist ) );
		}
		ink = max( ink, cInk );
	}
	const uint topF[ 10 ] = uint[ 10 ]( 1u, 3u, 5u, 7u, 9u, 10u, 8u, 6u, 4u, 2u );
	vec2 mP = uv - vec2( 0.0, 0.300 );
	if ( abs( mP.x ) < 0.42 && abs( mP.y ) < 0.036 ) {
		float uBlock = ( mP.x + 0.42 ) / 0.084;
		int bIdx = clamp( int( floor( uBlock ) ), 0, 9 );
		float fBlock = fract( uBlock );
		if ( fBlock < 0.04 || fBlock > 0.96 || abs( mP.y ) < 0.0018 ) {
			ink = 1.0;
		} else {
			bool isTop = mP.y < 0.0;
			float lwPh = float( isTop ? topF[ bIdx ] : uint( bIdx + 1 ) );
			float xLocal = ( fBlock - 0.04 ) / 0.92;
			float xSample = isTop ? ( xLocal + ( mP.y + 0.018 ) * 2.2 ) : xLocal;
			ink = max( ink, smoothstep( -0.15, 0.15, cos( xSample * lwPh * 18.849556 ) ) );
		}
	}
	for ( int i = 0; i < 10; ++i ) {
		float xC = -0.378 + float( i ) * 0.084;
		uint vT = topF[ i ], vB = uint( i + 1 );
		ink = max( ink, drawLabel2( uv, vec2( xC - 0.006, 0.236 ), cs, vT == 10u ? 49u : ( 48u + vT ), vT == 10u ? 48u : 0u ) );
		ink = max( ink, drawLabel2( uv, vec2( xC - 0.006, 0.348 ), cs, vB == 10u ? 49u : ( 48u + vB ), vB == 10u ? 48u : 0u ) );
		ink = max( ink, inkFill( sdBox( uv - vec2( xC - 0.042, 0.344 ), vec2( 0.0018, 0.011 ) ) ) );
	}
	// Bottom-center "SINE" test pattern (fine+coarse checkerboard S, vertical I, 3-stripe diagonal N, 3-bar horizontal E) + center triangle
	vec2 eP = uv - vec2( 0.0, 0.404 );
	if ( abs( eP.y ) <= 0.022 ) {
		float y01 = ( eP.y + 0.022 ) / 0.044;
		if ( eP.x >= -0.140 && eP.x <= -0.098 ) {
			int cx = int( floor( ( eP.x + 0.140 ) / 0.042 * 10.0 ) ), cy = int( floor( y01 * 10.0 ) );
			ink = max( ink, float( ( cx + cy ) & 1 ) );
		} else if ( eP.x > -0.098 && eP.x <= -0.056 ) {
			int cx = int( floor( ( eP.x + 0.098 ) / 0.042 * 5.0 ) ), cy = int( floor( y01 * 5.0 ) );
			ink = max( ink, ( eP.x >= -0.0644 ) ? 1.0 : float( ( cx + cy ) & 1 ) );
		} else if ( eP.x >= -0.042 && eP.x <= -0.030 ) {
			ink = 1.0;
		} else if ( eP.x >= -0.016 && eP.x <= 0.054 ) {
			if ( eP.x <= -0.004 || eP.x >= 0.042 )
				ink = 1.0;
			else {
				float uN = ( eP.x + 0.004 ) / 0.046;
				float dBand = abs( fract( ( uN - y01 ) * 2.0 + 0.5 ) - 0.5 );
				if ( dBand < 0.24 ) ink = 1.0;
			}
		} else if ( eP.x >= 0.066 && eP.x <= 0.138 ) {
			int row5 = int( floor( y01 * 5.0 ) );
			if ( row5 == 0 || row5 == 2 || row5 == 4 ) ink = 1.0;
		}
	}
	val = mix( val, 0.96, inkFill( sdTri( uv, vec2( 0.0, 0.452 ), vec2( -0.014, 0.482 ), vec2( 0.014, 0.482 ) ) ) );
	return mix( val, 0.03, clamp( ink, 0.0, 1.0 ) );
}
void evalNum3Stamped( vec2 uv, vec2 pos, vec2 cs, uint val, out float fgMask, out float bgMask ) {
	fgMask = 0.0;
	bgMask = 0.0;
	uint d[ 3 ] = uint[ 3 ]( val / 100u, ( val / 10u ) % 10u, val % 10u );
	bool activeSlot[ 3 ] = bool[ 3 ]( val >= 100u, val >= 10u, true );
	for ( int k = 0; k < 3; ++k ) {
		vec2 luv = ( uv - ( pos + vec2( float( k ) * cs.x * 0.92, 0.0 ) ) ) / cs;
		bgMask = max( bgMask, sampleCp437( 48u, luv ) );
		if ( activeSlot[ k ] ) fgMask = max( fgMask, sampleCp437( 48u + d[ k ], luv ) );
	}
}
vec3 evalMacbeth( vec2 uv ) {
	if ( abs( uv.x ) > 0.75 || abs( uv.y ) > 0.50 ) return vec3( 0.03 );
	const ivec3 PATCHES[ 24 ] = ivec3[ 24 ]( ivec3( 115, 82, 68 ), ivec3( 194, 150, 130 ), ivec3( 98, 122, 157 ), ivec3( 87, 108, 67 ), ivec3( 133, 128, 177 ), ivec3( 103, 189, 170 ), ivec3( 214, 126, 44 ), ivec3( 80, 91, 166 ), ivec3( 193, 90, 99 ), ivec3( 94, 60, 108 ), ivec3( 157, 188, 64 ), ivec3( 224, 163, 46 ), ivec3( 56, 61, 150 ), ivec3( 70, 148, 73 ), ivec3( 175, 54, 60 ), ivec3( 231, 199, 31 ), ivec3( 187, 86, 149 ), ivec3( 8, 133, 161 ), ivec3( 243, 243, 242 ), ivec3( 200, 200, 200 ), ivec3( 160, 160, 160 ), ivec3( 122, 122, 121 ), ivec3( 85, 85, 85 ), ivec3( 52, 52, 52 ) );
	vec2 gridUV = ( uv + vec2( 0.69, 0.455 ) ) / vec2( 1.38, 0.91 );
	if ( gridUV.x < 0.0 || gridUV.x >= 1.0 || gridUV.y < 0.0 || gridUV.y >= 1.0 ) return vec3( 0.03 );
	vec2 cell = gridUV * vec2( 6.0, 4.0 );
	ivec2 idx2 = clamp( ivec2( floor( cell ) ), ivec2( 0 ), ivec2( 5, 3 ) );
	vec2 fCell = fract( cell );
	if ( fCell.x < 0.065 || fCell.x > 0.935 || fCell.y < 0.065 || fCell.y > 0.935 ) return vec3( 0.03 );
	ivec3 rgb8 = PATCHES[ idx2.y * 6 + idx2.x ];
	vec3 baseCol = vec3( rgb8 ) / 255.0;
	vec2 cs = vec2( 0.044, 0.082 );
	float fg0, bg0, fg1, bg1, fg2, bg2;
	evalNum3Stamped( fCell, vec2( 0.255, 0.845 ), cs, uint( rgb8.r ), fg0, bg0 );
	evalNum3Stamped( fCell, vec2( 0.430, 0.845 ), cs, uint( rgb8.g ), fg1, bg1 );
	evalNum3Stamped( fCell, vec2( 0.605, 0.845 ), cs, uint( rgb8.b ), fg2, bg2 );
	float fgMask = max( fg0, max( fg1, fg2 ) ), bgMask = max( bg0, max( bg1, bg2 ) );
	bool isLight = ( idx2.y == 3 && idx2.x <= 1 );
	vec3 col = mix( baseCol, isLight ? vec3( 0.58 ) : mix( baseCol, vec3( 0.55 ), 0.38 ), bgMask * 0.35 );
	return mix( col, isLight ? vec3( 0.08 ) : vec3( 0.95 ), fgMask );
}
vec3 evalWindmill( vec2 uv ) {
	if ( abs( uv.x ) > 0.75 || abs( uv.y ) > 0.50 ) return vec3( 0.03 );
	vec3 col = vec3( 0.48 );
	if ( abs( uv.x ) > 0.722 || abs( uv.y ) > 0.472 ) {
		col = vec3( 0.03 );
		if ( uv.y > 0.472 && uv.x > -0.36 && uv.x < -0.02 ) {
			uint[ 28 ] u1 = uint[ 28 ]( 49, 48, 48, 88, 32, 76, 73, 78, 69, 83, 32, 80, 69, 82, 32, 73, 77, 65, 71, 69, 32, 72, 69, 73, 71, 72, 84, 0 );
			col = mix( col, vec3( 0.94 ), drawStr( uv, vec2( -0.345, 0.477 ), vec2( 0.011, 0.018 ), u1, 27 ) );
		}
	}
	for ( int sx = -1; sx <= 1; sx += 2 )
		for ( int sy = -1; sy <= 1; sy += 2 ) {
			vec2 s = vec2( float( sx ), float( sy ) );
			col = mix( col, vec3( 0.96 ), inkFill( sdTri( uv, vec2( 0.0, s.y * 0.472 ), vec2( -0.014, s.y * 0.498 ), vec2( 0.014, s.y * 0.498 ) ) ) );
			col = mix( col, vec3( 0.96 ), inkFill( sdTri( uv, vec2( s.x * 0.722, 0.0 ), vec2( s.x * 0.748, -0.014 ), vec2( s.x * 0.748, 0.014 ) ) ) );
			col = mix( col, vec3( 0.96 ), inkFill( sdTri( uv, vec2( s.x * 0.625, s.y * 0.472 ), vec2( s.x * 0.613, s.y * 0.496 ), vec2( s.x * 0.637, s.y * 0.496 ) ) ) );
			col = mix( col, vec3( 0.03 ), inkFill( sdBox( uv - vec2( s.x * 0.625, s.y * 0.456 ), vec2( 0.0022, 0.016 ) ) ) );
		}
	col = mix( col, vec3( 0.03 ), inkFill( sdTri( uv, vec2( 0.625, -0.456 ), vec2( 0.602, -0.468 ), vec2( 0.602, -0.444 ) ) ) );
	col = mix( col, vec3( 0.03 ), inkFill( sdTri( uv, vec2( -0.625, 0.456 ), vec2( -0.602, 0.468 ), vec2( -0.602, 0.444 ) ) ) );
	const float wx[ 3 ] = float[ 3 ]( -0.395, 0.0, 0.395 );
	const float wy[ 3 ] = float[ 3 ]( -0.340, 0.0, 0.340 );
	for ( int r = 0; r < 3; ++r )
		for ( int k = 0; k < 3; ++k ) {
			vec2 d = uv - vec2( wx[ k ], wy[ r ] );
			float cs = cos( 0.095 ), sn = sin( 0.095 );
			vec2 q = vec2( cs * d.x + sn * d.y, -sn * d.x + cs * d.y );
			float hs = ( r == 1 && k == 1 ) ? 0.098 : 0.114;
			if ( max( abs( q.x ), abs( q.y ) ) < hs ) {
				float a = mod( atan( q.y, q.x ) + 3.14159265, 1.5707963 );
				if ( a < 0.78539816 ) col = vec3( 0.22 );
			}
		}
	const vec3 cPatches[ 24 ] = vec3[ 24 ]( vec3( 0.62, 0.74, 0.25 ), vec3( 0.31, 0.36, 0.65 ), vec3( 0.27, 0.58, 0.29 ), vec3( 0.22, 0.24, 0.59 ), vec3( 0.69, 0.21, 0.24 ), vec3( 0.76, 0.59, 0.51 ), vec3( 0.37, 0.24, 0.42 ), vec3( 0.52, 0.50, 0.69 ), vec3( 0.73, 0.34, 0.58 ), vec3( 0.03, 0.52, 0.63 ), vec3( 0.91, 0.78, 0.12 ), vec3( 0.40, 0.74, 0.67 ), vec3( 0.45, 0.32, 0.27 ), vec3( 0.38, 0.48, 0.62 ), vec3( 0.76, 0.59, 0.51 ), vec3( 0.52, 0.50, 0.69 ), vec3( 0.84, 0.49, 0.17 ), vec3( 0.31, 0.36, 0.65 ), vec3( 0.34, 0.42, 0.26 ), vec3( 0.40, 0.74, 0.67 ), vec3( 0.88, 0.64, 0.18 ), vec3( 0.76, 0.35, 0.39 ), vec3( 0.62, 0.74, 0.25 ), vec3( 0.27, 0.58, 0.29 ) );
	const vec2 qOrg[ 4 ] = vec2[ 4 ]( vec2( -0.245, -0.320 ), vec2( 0.145, -0.320 ), vec2( -0.245, 0.140 ), vec2( 0.145, 0.140 ) );
	for ( int q = 0; q < 4; ++q ) {
		vec2 rel = uv - qOrg[ q ];
		if ( rel.x >= 0.0 && rel.x < 0.100 && rel.y >= 0.0 && rel.y < 0.180 ) {
			int cx = int( floor( rel.x / 0.050 ) ), cy = int( floor( rel.y / 0.060 ) );
			col = cPatches[ q * 6 + cy * 2 + cx ];
		}
	}
	// Circular ring of 20 stepped grayscale patches around center windmill (white at top -> black at bottom)
	for ( int g = 0; g < 20; ++g ) {
		float ang = -1.5707963 + float( g ) * 0.31415927;
		vec2 gc = vec2( cos( ang ), sin( ang ) ) * 0.196;
		if ( max( abs( uv.x - gc.x ), abs( uv.y - gc.y ) ) < 0.0255 ) {
			float tStep = abs( float( ( g <= 10 ) ? g : ( 20 - g ) ) ) / 10.0;
			col = vec3( mix( 0.96, 0.06, tStep ) );
		}
	}
	const vec2 regC[ 4 ] = vec2[ 4 ]( vec2( -0.305, -0.180 ), vec2( 0.305, -0.180 ), vec2( -0.305, 0.180 ), vec2( 0.305, 0.180 ) );
	for ( int i = 0; i < 4; ++i ) {
		vec2 dp = uv - regC[ i ];
		if ( length( dp ) < 0.028 ) col = vec3( ( dp.x * dp.y > 0.0 ) ? 0.03 : 0.96 );
	}
	col = mix( col, vec3( 0.03 ), inkFill( min( length( uv - vec2( 0.375, -0.180 ) ), length( uv - vec2( -0.375, 0.180 ) ) ) - 0.017 ) );
	vec4 horns[ 16 ] = vec4[ 16 ]( vec4( -0.665, -0.235, 0.215, 0.0 ), vec4( -0.665, 0.455, 0.215, 0.0 ), vec4( 0.665, -0.235, 0.215, 0.0 ), vec4( 0.665, 0.455, 0.215, 0.0 ), vec4( -0.600, 0.220, 0.365, 0.0 ), vec4( 0.600, -0.220, 0.365, 1.0 ), vec4( -0.400, -0.175, 0.275, 2.0 ), vec4( 0.400, 0.175, 0.275, 3.0 ), vec4( -0.125, -0.395, 0.130, 2.0 ), vec4( 0.195, -0.255, 0.130, 1.0 ), vec4( -0.195, 0.255, 0.130, 0.0 ), vec4( 0.125, 0.395, 0.130, 3.0 ), vec4( -0.118, 0.115, 0.225, 0.0 ), vec4( 0.118, -0.115, 0.225, 1.0 ), vec4( 0.115, -0.122, 0.225, 2.0 ), vec4( -0.115, 0.122, 0.225, 3.0 ) );
	for ( int h = 0; h < 16; ++h ) {
		vec4 hd = horns[ h ];
		vec2 hp = ( hd.w < 0.5 ) ? vec2( uv.x - hd.x, hd.y - uv.y ) : ( hd.w < 1.5 ) ? vec2( uv.x - hd.x, uv.y - hd.y ) : ( hd.w < 2.5 ) ? vec2( uv.y - hd.y, hd.x - uv.x ) : vec2( uv.y - hd.y, uv.x - hd.x );
		float w0 = ( h >= 8 && h <= 11 ) ? 0.025 : ( h >= 12 ? 0.013 : 0.023 );
		float w1 = ( h >= 8 && h <= 11 ) ? 0.0065 : ( h >= 12 ? 0.0038 : 0.0050 );
		if ( hp.y >= 0.0 && hp.y <= hd.z ) {
			float hw = ( w0 * w1 ) / mix( w1, w0, hp.y / hd.z );
			if ( abs( hp.x ) <= hw + 0.0012 ) {
				float uBar = clamp( hp.x / hw, -1.0, 1.0 ) * 2.25;
				float dBar = abs( fract( uBar + 0.5 ) - 0.5 ) * ( hw / 2.25 );
				float halfStripe = 0.26 * ( hw / 2.25 );
				float barInk = smoothstep( halfStripe + 0.0007, max( 0.0, halfStripe - 0.0005 ), dBar );
				col = mix( col, mix( vec3( 0.96 ), vec3( 0.03 ), barInk ), smoothstep( hw + 0.0012, hw - 0.0004, abs( hp.x ) ) );
			}
		}
	}
	vec2 lCs = vec2( 0.0068, 0.012 );
	float tInk = 0.0;
	const uint n6[ 6 ] = uint[ 6 ]( 2u, 5u, 10u, 15u, 20u, 25u );
	for ( int h = 0; h < 16; ++h ) {
		vec4 hd = horns[ h ];
		vec2 hp = ( hd.w < 0.5 ) ? vec2( uv.x - hd.x, hd.y - uv.y ) : ( hd.w < 1.5 ) ? vec2( uv.x - hd.x, uv.y - hd.y ) : ( hd.w < 2.5 ) ? vec2( uv.y - hd.y, hd.x - uv.x ) : vec2( uv.y - hd.y, uv.x - hd.x );
		float sideSign = ( h == 0 || h == 1 || h == 4 || h == 6 || h == 8 || h == 10 || h == 12 || h == 14 ) ? 1.0 : -1.0;
		float w0 = ( h >= 8 && h <= 11 ) ? 0.025 : ( h >= 12 ? 0.013 : 0.023 );
		int steps = ( h >= 8 && h <= 11 ) ? 2 : ( h >= 12 ? 3 : 5 );
		for ( int s = 0; s <= steps; ++s ) {
			float yTick = ( float( s ) / float( steps ) ) * hd.z;
			vec2 tp = hp - vec2( sideSign * ( w0 + 0.006 ), yTick );
			tInk = max( tInk, inkFill( sdBox( tp, vec2( 0.0045, 0.0013 ) ) ) );
			uint num = ( h >= 8 && h <= 11 ) ? uint( 2 + s ) : ( h >= 12 ? uint( 5 + s * 5 ) : n6[ s ] );
			vec2 lp = uv - vec2( sideSign > 0.0 ? 0.011 : -0.023, -0.005 ) - ( uv - hp + vec2( sideSign * ( w0 + 0.006 ), yTick ) );
			uint dA = ( num >= 10u ) ? ( 48u + num / 10u ) : ( 48u + num ), dB = ( num >= 10u ) ? ( 48u + num % 10u ) : 0u;
			tInk = max( tInk, drawLabel2( uv, uv - tp + vec2( sideSign > 0.0 ? 0.007 : -0.019, -0.005 ), lCs, dA, dB ) );
		}
	}
	return mix( col, vec3( 0.03 ), tInk );
}
float drawKoanaLabelRot( vec2 uv, vec2 pos, vec2 cs, float ang, uint[ 4 ] ch, int len ) {
	float csA = cos( ang ), snA = sin( ang );
	vec2 d = uv - pos;
	vec2 loc = vec2( csA * d.x + snA * d.y, -snA * d.x + csA * d.y );
	float m = 0.0, xCur = 0.0;
	for ( int i = 0; i < len; ++i ) {
		if ( ch[ i ] == 46u ) {
			m = max( m, inkFill( length( loc - vec2( xCur + cs.x * 0.22, cs.y * 0.84 ) ) - cs.x * 0.14 ) );
			xCur += cs.x * 0.48;
		} else {
			m = max( m, sampleCp437( ch[ i ], ( loc - vec2( xCur, 0.0 ) ) / cs ) );
			xCur += cs.x * 0.86;
		}
	}
	return m;
}
float koanaTriplet( float coord, float rMid, float pitch, bool insideWedge ) {
	if ( !insideWedge ) return 0.0;
	float d = coord - rMid;
	if ( abs( d ) > pitch * 1.25 ) return 0.0;
	float barDist = min( abs( d ), abs( abs( d ) - pitch ) );
	return smoothstep( pitch * 0.27, pitch * 0.21, barDist );
}
float evalKoanaJis( vec2 uv ) {
	vec2 apex = vec2( 0.0, -0.22 );
	vec2 d = uv - apex;
	float wht = max( inkFill( length( d - vec2( 0.0, 0.002 ) ) - 0.013 ), inkFill( length( d - vec2( 0.0, -0.042 ) ) - 0.007 ) );
	const uint s32[ 36 ] = uint[ 36 ]( 51u, 46u, 50u, 0u, 50u, 46u, 53u, 0u, 50u, 46u, 48u, 0u, 49u, 46u, 54u, 0u, 49u, 46u, 50u, 53u, 49u, 46u, 48u, 0u, 48u, 46u, 56u, 0u, 48u, 46u, 54u, 51u, 48u, 46u, 53u, 0u );
	const int l32[ 9 ] = int[ 9 ]( 3, 3, 3, 3, 4, 3, 3, 4, 3 );
	const uint s35[ 36 ] = uint[ 36 ]( 51u, 46u, 53u, 0u, 50u, 46u, 56u, 0u, 50u, 46u, 50u, 0u, 49u, 46u, 56u, 0u, 49u, 46u, 52u, 0u, 49u, 46u, 49u, 0u, 48u, 46u, 57u, 0u, 48u, 46u, 55u, 51u, 48u, 46u, 53u, 54u );
	const int l35[ 9 ] = int[ 9 ]( 3, 3, 3, 3, 3, 3, 3, 4, 4 );
	float uL = 0.70710678 * ( d.y - d.x ), uR = 0.70710678 * ( d.y + d.x );
	float rCur = 0.34;
	for ( int k = 0; k < 9; ++k ) {
		float sc = pow( 0.794328, float( k ) ), pairW = 0.070 * sc, rMid = rCur - pairW * 0.5, sep = pairW * 0.17, hw = pairW * 0.082;
		if ( d.y >= 0.003 && d.x < 0.0 && d.y <= -d.x && abs( uL - rMid ) <= pairW * 0.36 ) wht = max( wht, smoothstep( hw * 1.15, hw * 0.85, abs( abs( uL - rMid ) - sep ) ) );
		if ( d.y >= 0.003 && d.x > 0.0 && d.y <= d.x && abs( uR - rMid ) <= pairW * 0.36 ) wht = max( wht, smoothstep( hw * 1.15, hw * 0.85, abs( abs( uR - rMid ) - sep ) ) );
		vec2 cs = vec2( 0.036, 0.056 ) * sc;
		uint[ 4 ] ch = uint[ 4 ]( s32[ k * 4 ], s32[ k * 4 + 1 ], s32[ k * 4 + 2 ], s32[ k * 4 + 3 ] );
		float xTop = rMid * 1.41421356, wTxt = cs.x * ( float( l32[ k ] - 2 ) * 0.86 + 0.48 );
		wht = max( wht, drawKoanaLabelRot( uv, apex + vec2( -xTop - cs.y * 0.5, -0.006 * sc ), cs, -1.5707963, ch, l32[ k ] ) );
		wht = max( wht, drawKoanaLabelRot( uv, apex + vec2( xTop - cs.y * 0.5, -0.006 * sc ), cs, -1.5707963, ch, l32[ k ] ) );
		rCur -= pairW;
	}
	float rCur2 = 0.34 * 0.89125;
	for ( int k = 0; k < 9; ++k ) {
		float sc = pow( 0.794328, float( k ) ) * 0.89125, pairW = 0.070 * sc, rMid = rCur2 - pairW * 0.5, sep = pairW * 0.17, hw = pairW * 0.082;
		vec2 cs = vec2( 0.032, 0.054 ) * sc;
		uint[ 4 ] ch = uint[ 4 ]( s35[ k * 4 ], s35[ k * 4 + 1 ], s35[ k * 4 + 2 ], s35[ k * 4 + 3 ] );
		float wTxt = cs.x * ( float( l35[ k ] - 2 ) * 0.86 + 0.48 );
		float gap = wTxt * 0.5 + 0.010 * sc;
		if ( d.x <= -gap && d.y >= -d.x + 0.003 && abs( uL - rMid ) <= pairW * 0.36 ) wht = max( wht, smoothstep( hw * 1.15, hw * 0.85, abs( abs( uL - rMid ) - sep ) ) );
		if ( d.x >= gap && d.y >= d.x + 0.003 && abs( uR - rMid ) <= pairW * 0.36 ) wht = max( wht, smoothstep( hw * 1.15, hw * 0.85, abs( abs( uR - rMid ) - sep ) ) );
		wht = max( wht, drawKoanaLabelRot( uv, apex + vec2( -wTxt * 0.5, rMid * 1.41421356 - cs.y * 0.5 ), cs, 0.0, ch, l35[ k ] ) );
		rCur2 -= pairW;
	}
	return mix( 0.03, 0.96, clamp( wht, 0.0, 1.0 ) );
}
vec3 evalChart( vec2 uv ) {
	if ( fontMeta.y == 4u ) return vec3( evalKoanaJis( uv ) );
	if ( fontMeta.y == 3u ) return evalWindmill( uv );
	if ( fontMeta.y == 2u ) return evalMacbeth( uv );
	return vec3( ( fontMeta.y == 1u ) ? evalUsaf1951( uv ) : evalIso12233( uv ) );
}
bool traceSensorRay( vec3 pos, vec3 dir, float invLambda2, out vec3 outPos, out vec3 outDir ) {
	int count = int( lensMeta.y + 0.5 );
	for ( int i = count - 1; i >= 0; --i ) {
		gpuInterface_t itf = interfaces[ i ];
		float nextN = itf.frontCauchyA + itf.frontCauchyB * invLambda2, prevN = itf.backCauchyA + itf.backCauchyB * invLambda2;
		float sa = itf.semiAperture * ( itf.interfaceCode == 0 ? simMeta.w : 1.0 );
		vec3 hitPos = pos, nrm = vec3( 0.0, 0.0, 1.0 );
		if ( abs( itf.radius ) < 1e-4 ) {
			float t = ( itf.axisPos - pos.z ) / dir.z;
			if ( t <= 0.0 ) return false;
			hitPos = pos + dir * t;
		} else {
			float R = itf.radius, absR = abs( R );
			vec3 ctr = vec3( 0.0, 0.0, itf.axisPos + R ), oc = pos - ctr;
			float b = dot( oc, dir ), disc = b * b - ( dot( oc, oc ) - absR * absR );
			if ( disc < 0.0 ) return false;
			float sq = sqrt( disc ), t = ( R > 0.0 ) ? ( -b + sq ) : ( -b - sq );
			if ( t <= 0.0 ) return false;
			hitPos = pos + dir * t;
			nrm = normalize( hitPos - ctr );
			if ( dot( nrm, dir ) > 0.0 ) nrm = -nrm;
		}
		if ( length( hitPos.xy ) > sa ) return false;
		if ( itf.interfaceCode != 0 ) {
			float eta = prevN / nextN, cosI = -dot( nrm, dir ), sinT2 = eta * eta * max( 0.0, 1.0 - cosI * cosI );
			if ( sinT2 >= 1.0 ) return false;
			dir = normalize( eta * dir + ( eta * cosI - sqrt( 1.0 - sinT2 ) ) * nrm );
		}
		pos = hitPos;
	}
	outPos = pos;
	outDir = dir;
	return true;
}
void main() {
	vec2 res = max( vec2( 1.0 ), renderMeta.xy ), uv = gl_FragCoord.xy / res;
	if ( renderMeta.w > 0.5 || int( lensMeta.y + 0.5 ) <= 0 ) {
		float ar = res.x / res.y;
		outColor = vec4( evalChart( vec2( ( uv.x - 0.5 ) * ar * ( 1.0 / 1.5 ), uv.y - 0.5 ) * 1.04 ), 1.0 );
		return;
	}
	rng_state = uint( gl_FragCoord.x ) * 1973u + uint( gl_FragCoord.y ) * 9277u + uint( renderMeta.z ) * 26699u + 1u;
	float rearZ = interfaces[ max( 0, int( lensMeta.y + 0.5 ) - 1 ) ].axisPos, rearSA = interfaces[ max( 0, int( lensMeta.y + 0.5 ) - 1 ) ].semiAperture * 1.05;
	vec3 accum = vec3( 0.0 );
	for ( int s = 0; s < 16; ++s ) {
		vec2 jit = ( vec2( float( PCGHash() ) / 4294967296.0, float( PCGHash() ) / 4294967296.0 ) - 0.5 ) / res, sUV = ( uv + jit ) - 0.5;
		vec3 filmPt = vec3( -sUV.x * lensMeta.z, -sUV.y * lensMeta.w, lensMeta.x ), rayDir = normalize( vec3( randCircle( float( PCGHash() ) / 4294967296.0, float( PCGHash() ) / 4294967296.0 ) * rearSA, rearZ ) - filmPt );
		float lambdaNm = mix( 380.0, 780.0, float( PCGHash() ) / 4294967296.0 ), lambdaUm = lambdaNm * 0.001;
		vec3 pOut, dOut;
		if ( traceSensorRay( filmPt, rayDir, 1.0 / ( lambdaUm * lambdaUm ), pOut, dOut ) && dOut.z < -1e-4 ) {
			float tChart = ( -simMeta.x - pOut.z ) / dOut.z;
			if ( tChart > 0.0 ) accum += wl_rgb( lambdaNm ) * evalChart( ( pOut + dOut * tChart ).xy / max( 1.0, simMeta.y ) );
		}
	}
	outColor = vec4( clamp( ( accum / 16.0 ) * 3.73, 0.0, 1.0 ), 1.0 / ( renderMeta.z + 1.0 ) );
}
