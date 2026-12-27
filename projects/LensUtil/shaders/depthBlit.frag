#version 460
#extension GL_EXT_samplerless_texture_functions : require
#include "bindlessTypes.h"
layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;
layout( location = 0 ) out vec4 outColor;
void main() {
	vec4 acc = vec4( 0.0 );
	if ( pc.param0 != 0xFFFFFFFFu ) {
		ivec2 srcSz = textureSize( globalTextures[ nonuniformEXT( pc.param0 ) ], 0 );
		ivec2 dstSz = ivec2( pc.param1 & 0xFFFFu, ( pc.param1 >> 16u ) & 0xFFFFu );
		if ( dstSz.x <= 0 || dstSz.y <= 0 ) dstSz = srcSz;
		if ( srcSz == dstSz ) {
			ivec2 tc = clamp( ivec2( gl_FragCoord.xy ), ivec2( 0 ), max( ivec2( 0 ), srcSz - ivec2( 1 ) ) );
			acc = texelFetch( globalTextures[ nonuniformEXT( pc.param0 ) ], tc, 0 );
		} else {
			vec2 dstF = vec2( max( ivec2( 1 ), dstSz ) );
			vec2 srcF = vec2( max( ivec2( 1 ), srcSz ) );
			float margin = 0.04;
			vec2 avail = dstF * ( 1.0 - 2.0 * margin );
			float scale = min( avail.x / srcF.x, avail.y / srcF.y );
			vec2 boxSz = srcF * scale;
			vec2 boxMin = 0.5 * ( dstF - boxSz );
			vec2 boxMax = boxMin + boxSz;
			vec2 fp = gl_FragCoord.xy;
			if ( fp.x < boxMin.x || fp.y < boxMin.y || fp.x >= boxMax.x || fp.y >= boxMax.y ) {
				bool border = ( fp.x >= boxMin.x - 1.0 && fp.y >= boxMin.y - 1.0 && fp.x < boxMax.x + 1.0 && fp.y < boxMax.y + 1.0 );
				outColor = vec4( border ? vec3( 0.16, 0.14, 0.22 ) : vec3( 0.0 ), 1.0 );
				gl_FragDepth = 0.0;
				return;
			}
			vec2 uv = ( fp - boxMin ) / max( vec2( 1.0 ), boxSz );
			acc = sampleBindless( pc.param0, SAMPLER_LINEAR_CLAMP, uv );
		}
	}
	vec3 x = max( vec3( 0.0 ), acc.rgb );
	vec3 mapped = clamp( ( x * ( 2.51 * x + 0.03 ) ) / ( x * ( 2.43 * x + 0.59 ) + 0.14 ), 0.0, 1.0 );
	vec3 srgb = mix( mapped * 12.92, 1.055 * pow( max( mapped, vec3( 0.0 ) ), vec3( 1.0 / 2.4 ) ) - 0.055, step( vec3( 0.0031308 ), mapped ) );
	outColor = vec4( clamp( srgb, 0.0, 1.0 ), 1.0 );
	gl_FragDepth = clamp( acc.a, 0.0, 1.0 );
}
