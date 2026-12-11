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

	float t	     = float( pc.frame );
	vec3 axis    = normalize( vec3( 0.65, 1.0, 0.42 ) );
	vec3 p	     = rotate3D( t * 0.022, axis ) * ( verts[ edges[ gl_VertexIndex ] ] * 0.34 );
	float aspect = float( pc.param0 ) / max( 1.0, float( pc.param1 ) );
	p.x /= aspect;

	float depthZ = 0.50 + p.z * 0.25;
	gl_Position  = vec4( p.xy, clamp( depthZ, 0.05, 0.95 ), 1.0 );

	vec3 baseCol = 0.58 + 0.42 * cos( tau * ( t * 0.0025 + vec3( 0.0, 0.33, 0.67 ) ) );
	float shade  = clamp( 0.68 + 0.32 * ( p.z / 0.55 ), 0.35, 1.20 );
	outColor     = baseCol * shade;
}
