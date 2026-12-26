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
void main() {
	float d = 0.0;
	if ( pc.param0 != 0xFFFFFFFFu ) {
		ivec2 sz = textureSize( globalTextures[ nonuniformEXT( pc.param0 ) ], 0 );
		ivec2 tc = clamp( ivec2( gl_FragCoord.xy ), ivec2( 0 ), max( ivec2( 0 ), sz - ivec2( 1 ) ) );
		d = texelFetch( globalTextures[ nonuniformEXT( pc.param0 ) ], tc, 0 ).a;
	}
	gl_FragDepth = clamp( d, 0.0, 1.0 );
}
