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
		ivec2 sz = textureSize( globalTextures[ nonuniformEXT( pc.param0 ) ], 0 );
		ivec2 tc = clamp( ivec2( gl_FragCoord.xy ), ivec2( 0 ), max( ivec2( 0 ), sz - ivec2( 1 ) ) );
		acc = texelFetch( globalTextures[ nonuniformEXT( pc.param0 ) ], tc, 0 );
	}
	vec3 x = max( vec3( 0.0 ), acc.rgb );
	vec3 mapped = clamp( ( x * ( 2.51 * x + 0.03 ) ) / ( x * ( 2.43 * x + 0.59 ) + 0.14 ), 0.0, 1.0 );
	vec3 srgb = mix( mapped * 12.92, 1.055 * pow( max( mapped, vec3( 0.0 ) ), vec3( 1.0 / 2.4 ) ) - 0.055, step( vec3( 0.0031308 ), mapped ) );
	outColor = vec4( clamp( srgb, 0.0, 1.0 ), 1.0 );
	gl_FragDepth = clamp( acc.a, 0.0, 1.0 );
}
