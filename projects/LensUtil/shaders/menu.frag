#version 460
#extension GL_EXT_samplerless_texture_functions : require
#include "bindlessTypes.h"

layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0; // resX | (resY << 16)
	uint param1; // floatBits(scrollIdx)
}
pc;

layout( set = 1, binding = 0 ) uniform MenuParams {
	uvec4 menuMeta; // x = cp437TexId, y = itemCount
	uvec4 itemLabels[ 8 ][ 4 ];
};

layout( location = 0 ) out vec4 outColor;
layout( location = 1 ) out uint outPickId;

float sampleCp437( uint ch, vec2 localUV ) {
	if ( ch <= 32u || menuMeta.x == 0xFFFFFFFFu || localUV.x < 0.0 || localUV.y < 0.0 || localUV.x >= 1.0 || localUV.y >= 1.0 ) return 0.0;
	ivec2 px = ivec2( int( ch & 15u ), int( ch >> 4u ) ) * ivec2( 8, 16 ) + ivec2( floor( localUV * vec2( 8.0, 16.0 ) ) );
	return texelFetch( globalTextures[ nonuniformEXT( menuMeta.x ) ], px, 0 ).r;
}

float drawMenuLabel( int idx, vec2 relUv, vec2 chSz ) {
	if ( relUv.y < 0.0 || relUv.y >= chSz.y || relUv.x < 0.0 ) return 0.0;
	int ci = int( floor( relUv.x / chSz.x ) );
	if ( ci < 0 || ci >= 16 ) return 0.0;
	uint ch = itemLabels[ idx ][ uint( ci ) >> 2u ][ uint( ci ) & 3u ];
	vec2 luv = vec2( fract( relUv.x / chSz.x ), relUv.y / chSz.y );
	return sampleCp437( ch, luv );
}

void main() {
	vec2 res = vec2( float( pc.param0 & 0xFFFFu ), float( pc.param0 >> 16u ) );
	vec2 uv = ( gl_FragCoord.xy / max( vec2( 1.0 ), res ) ) * 2.0 - 1.0;
	uv.x *= res.x / max( 1.0, res.y );

	float sel = uintBitsToFloat( pc.param1 );
	vec2 hub = vec2( -0.52, 0.0 );
	vec2 d = uv - hub;
	float r = length( d );
	float ang = atan( d.y, d.x );

	vec3 col = vec3( 0.0 );
	col += vec3( 0.36, 0.42, 0.68 ) * ( exp( -r * r * 18.0 ) + 0.35 * smoothstep( 0.24, 0.21, r ) * 0.75 );
	col += vec3( 0.24, 0.28, 0.42 ) * smoothstep( 0.008, 0.0, abs( r - 0.46 ) ) * smoothstep( 0.85, 0.35, abs( ang ) );

	uint pickId = 0u;
	int count = int( min( menuMeta.y, 8u ) );
	for ( int i = 0; i < count; ++i ) {
		float rel = float( i ) - sel;
		float a = -rel * 0.34;
		float focus = exp( -rel * rel * 3.0 );
		vec2 pod = hub + vec2( cos( a ), sin( a ) ) * 0.46;
		vec3 accent = ( i == 0 ) ? vec3( 0.85, 0.25, 0.35 ) : ( i == 1 ) ? vec3( 0.22, 0.78, 0.48 ) : ( i == 2 ) ? vec3( 0.26, 0.55, 0.95 ) : ( i == 3 ) ? vec3( 0.18, 0.82, 0.86 ) : vec3( 0.72, 0.36, 0.96 );

		float podMask = smoothstep( mix( 0.042, 0.056, focus ), mix( 0.032, 0.046, focus ), length( uv - pod ) );
		vec2 bRel = uv - ( pod + vec2( 0.08, 0.0 ) );
		float blade = step( 0.0, bRel.x ) * step( bRel.x, mix( 0.55, 0.68, focus ) ) * smoothstep( 0.036, 0.030, abs( bRel.y ) );

		if ( podMask > 0.05 || blade > 0.05 ) pickId = uint( i + 1 );
		vec3 bladeCol = mix( vec3( 0.14, 0.16, 0.24 ), accent, 0.18 + 0.35 * focus );
		vec2 chSz = vec2( 0.022, 0.044 );
		float glyph = drawMenuLabel( i, bRel - vec2( 0.028, -chSz.y * 0.5 ), chSz );
		vec3 textCol = mix( vec3( 0.70, 0.75, 0.88 ), vec3( 1.0 ), focus );
		bladeCol = mix( bladeCol, textCol, glyph );

		col = mix( col, bladeCol, blade * 0.85 );
		col = mix( col, mix( vec3( 0.35, 0.40, 0.55 ), accent, 0.35 + 0.65 * focus ), podMask );
	}
	outColor = vec4( col, 1.0 );
	outPickId = pickId;
}
