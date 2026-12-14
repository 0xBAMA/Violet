#version 450
layout( push_constant ) uniform PushConstants {
	uint wangSeed; // u0 | (v0 << 16)
	uint frame;
	uint param0; // texId
	uint param1; // u1 | (v1 << 16)
}
pc;

layout( location = 0 ) out vec2 outUV;
layout( location = 1 ) flat out uint outTexId;

void main() {
	const vec2 corners[ 6 ] =
	    vec2[ 6 ]( vec2( 0.0, 0.0 ), vec2( 1.0, 0.0 ), vec2( 1.0, 1.0 ), vec2( 0.0, 0.0 ), vec2( 1.0, 1.0 ), vec2( 0.0, 1.0 ) );
	vec2 uv	    = corners[ gl_VertexIndex ];
	vec2 ndc0   = vec2( float( pc.wangSeed & 0xFFFFu ) / 65535.0, float( ( pc.wangSeed >> 16u ) & 0xFFFFu ) / 65535.0 ) * 2.0 - 1.0;
	vec2 ndc1   = vec2( float( pc.param1 & 0xFFFFu ) / 65535.0, float( ( pc.param1 >> 16u ) & 0xFFFFu ) / 65535.0 ) * 2.0 - 1.0;
	gl_Position = vec4( mix( ndc0, ndc1, uv ), 0.01, 1.0 );
	outUV	    = uv;
	outTexId    = pc.param0;
}
