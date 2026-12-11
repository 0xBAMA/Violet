#version 450
#include "bindlessTypes.h"

layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint texIndex;
	uint packedData;
}
pc;

layout( location = 0 ) out vec2 outUV;
layout( location = 1 ) flat out uint outTexIndex;
layout( location = 2 ) flat out uint outSeed;

void main() {
	const vec2 corners[ 6 ] =
	    vec2[ 6 ]( vec2( -1.0, -1.0 ), vec2( 1.0, -1.0 ), vec2( 1.0, 1.0 ), vec2( -1.0, -1.0 ), vec2( 1.0, 1.0 ), vec2( -1.0, 1.0 ) );
	const vec2 uvs[ 6 ] = vec2[ 6 ]( vec2( 0.0, 0.0 ), vec2( 1.0, 0.0 ), vec2( 1.0, 1.0 ), vec2( 0.0, 0.0 ), vec2( 1.0, 1.0 ), vec2( 0.0, 1.0 ) );
	vec2 center =
	    vec2( float( pc.packedData & 0xFFFFu ) / 65535.0 * 2.0 - 1.0, float( ( pc.packedData >> 16u ) & 0xFFFFu ) / 65535.0 * 2.0 - 1.0 );
	vec2 halfSize = vec2( 0.18, 0.11 );
	gl_Position   = vec4( center + corners[ gl_VertexIndex ] * halfSize, 0.5, 1.0 );
	outUV	      = uvs[ gl_VertexIndex ];
	outTexIndex   = pc.texIndex;
	outSeed	      = pc.wangSeed;
}
