#version 450
layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;

layout( location = 0 ) out vec3 outColor;

void main() {
	const vec2 basePos[ 3 ] = vec2[ 3 ]( vec2( 0.00, -0.55 ), vec2( 0.50, 0.40 ), vec2( -0.50, 0.40 ) );
	const vec3 colors[ 3 ]	= vec3[ 3 ]( vec3( 0.65, 0.35, 1.00 ), vec3( 0.20, 0.85, 0.95 ), vec3( 1.00, 0.30, 0.65 ) );
	float angle		= float( pc.frame ) * 0.015;
	float c			= cos( angle );
	float s			= sin( angle );
	vec2 p			= basePos[ gl_VertexIndex ];
	vec2 rotPos		= vec2( p.x * c - p.y * s, p.x * s + p.y * c );
	gl_Position		= vec4( rotPos, 0.5, 1.0 );
	outColor		= colors[ gl_VertexIndex ];
}
