#version 450
#include "common.glsl"

layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;

layout( location = 0 ) out vec3 outColor;

void main() {
	const float phi	       = 1.61803398875;
	const vec3 verts[ 12 ] = vec3[ 12 ]( vec3( 0.0, 1.0, phi ), vec3( 0.0, -1.0, phi ), vec3( 0.0, 1.0, -phi ), vec3( 0.0, -1.0, -phi ),
					     vec3( 1.0, phi, 0.0 ), vec3( -1.0, phi, 0.0 ), vec3( 1.0, -phi, 0.0 ), vec3( -1.0, -phi, 0.0 ),
					     vec3( phi, 0.0, 1.0 ), vec3( phi, 0.0, -1.0 ), vec3( -phi, 0.0, 1.0 ), vec3( -phi, 0.0, -1.0 ) );

	const uint edges[ 60 ] = uint[ 60 ]( 0, 1, 0, 4, 0, 5, 0, 8, 0, 10, 1, 6, 1, 7, 1, 8, 1, 10, 2, 3, 2, 4, 2, 5, 2, 9, 2, 11, 3, 6, 3, 7, 3, 9,
					     3, 11, 4, 5, 4, 8, 4, 9, 5, 10, 5, 11, 6, 7, 6, 8, 6, 9, 7, 10, 7, 11, 8, 9, 10, 11 );

	const vec3 axes[ 4 ] = vec3[ 4 ]( normalize( vec3( 1.0, 0.7, 0.4 ) ), normalize( vec3( -0.6, 1.0, 0.5 ) ),
					  normalize( vec3( 0.4, -0.8, 0.9 ) ), normalize( vec3( -0.9, -0.5, 0.6 ) ) );

	const vec2 speeds[ 4 ] = vec2[ 4 ]( vec2( 0.0085, 0.0063 ), vec2( -0.0071, 0.0092 ), vec2( 0.0064, -0.0078 ), vec2( -0.0090, -0.0057 ) );

	const vec2 phases[ 4 ] = vec2[ 4 ]( vec2( 0.25, 0.60 ), vec2( 1.35, 0.30 ), vec2( 0.75, 1.65 ), vec2( 1.70, 1.15 ) );

	uint id	    = uint( gl_InstanceIndex ) & 3u;
	float t	    = float( pc.frame );
	float bound = 0.84;

	// Ping-pong triangle wave bounce in [-bound, +bound]
	vec2 u	    = phases[ id ] + t * speeds[ id ];
	vec2 bounce = ( abs( mod( u, 2.0 ) - 1.0 ) * 2.0 - 1.0 ) * bound;

	// Roll angle coupled to travel + continuous spin
	float angle = t * ( 0.022 + 0.005 * float( id ) ) + float( id ) * 1.1;
	vec3 p	    = rotate3D( angle, axes[ id ] ) * ( verts[ edges[ gl_VertexIndex ] ] * 0.068 );

	float aspect = float( pc.param0 ) / max( 1.0, float( pc.param1 ) );
	p.x /= aspect;

	float depthZ = 0.45 + 0.08 * float( id ) + p.z * 0.15;
	gl_Position  = vec4( bounce + p.xy, clamp( depthZ, 0.05, 0.95 ), 1.0 );

	vec3 baseCol = 0.55 + 0.45 * cos( tau * ( float( id ) * 0.25 + vec3( 0.0, 0.33, 0.67 ) ) );
	float shade  = clamp( 0.65 + 0.35 * ( p.z / 0.12 ), 0.35, 1.15 );
	outColor     = baseCol * shade;
}
