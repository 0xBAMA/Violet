#version 450

struct treeCapsule_t {
	vec4 aRadius;
	vec4 bRadius;
	vec4 colorA;
	vec4 colorB;
};

layout( set = 1, binding = 0 ) uniform cameraUBO_t {
	mat4 viewProj;
	vec4 camRight;
	vec4 camUp;
	vec4 eyePos;
}
cam;

layout( std430, set = 1, binding = 1 ) readonly buffer capsuleSSBO_t {
	treeCapsule_t capsules[];
};

layout( location = 0 ) out vec3 outWorldPos;
layout( location = 1 ) flat out uint outCapIdx;

const vec3 CUBE_CORNERS[ 8 ] = vec3[ 8 ]( vec3( -1.0, -1.0, -1.0 ), vec3( 1.0, -1.0, -1.0 ), vec3( 1.0, 1.0, -1.0 ), vec3( -1.0, 1.0, -1.0 ),
					  vec3( -1.0, -1.0, 1.0 ), vec3( 1.0, -1.0, 1.0 ), vec3( 1.0, 1.0, 1.0 ), vec3( -1.0, 1.0, 1.0 ) );

const int CUBE_INDICES[ 36 ] =
    int[ 36 ]( 0, 1, 2, 2, 3, 0, 1, 5, 6, 6, 2, 1, 5, 4, 7, 7, 6, 5, 4, 0, 3, 3, 7, 4, 3, 2, 6, 6, 7, 3, 4, 5, 1, 1, 0, 4 );

void main() {
	uint idx	= gl_InstanceIndex;
	treeCapsule_t c = capsules[ idx ];

	vec3 pa	   = c.aRadius.xyz;
	vec3 pb	   = c.bRadius.xyz;
	float maxR = max( c.aRadius.w, c.bRadius.w );
	vec3 ba	   = pb - pa;
	float len  = length( ba );

	if ( maxR <= 1e-5 || len > 0.35 || any( isnan( pa ) ) || any( isnan( pb ) ) ) {
		gl_Position = vec4( 0.0, 0.0, 0.0, 1.0 );
		outWorldPos = vec3( 0.0 );
		outCapIdx   = idx;
		return;
	}

	vec3 axis  = ( len > 1e-6 ) ? ( ba / len ) : vec3( 0.0, 1.0, 0.0 );
	vec3 upRef = ( abs( axis.y ) < 0.99 ) ? vec3( 0.0, 1.0, 0.0 ) : vec3( 1.0, 0.0, 0.0 );
	vec3 sideX = normalize( cross( upRef, axis ) );
	vec3 sideZ = cross( axis, sideX );

	float pad   = maxR * 1.08;
	vec3 center = 0.5 * ( pa + pb );
	vec3 corner = CUBE_CORNERS[ CUBE_INDICES[ gl_VertexIndex ] ];

	vec3 wp = center + axis * ( corner.y * ( 0.5 * len + pad ) ) + sideX * ( corner.x * pad ) + sideZ * ( corner.z * pad );

	outWorldPos = wp;
	outCapIdx   = idx;
	vec4 clp    = cam.viewProj * vec4( wp, 1.0 );
	clp.z	    = clp.w - clp.z;
	gl_Position = clp;
}
