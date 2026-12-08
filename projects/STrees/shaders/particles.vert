#version 450
struct particle_t {
	vec4 posInvMass;
	vec4 prevRadius;
	vec4 velMat;
	vec4 color;
};
layout( set = 1, binding = 0 ) uniform CameraUBO {
	mat4 viewProj;
	vec4 camRight;
	vec4 camUp;
	vec4 eyePos;
}
cam;
layout( set = 1, binding = 1, std430 ) readonly buffer Particles {
	particle_t p[];
};
layout( location = 0 ) out vec2 outUV;
layout( location = 1 ) out vec3 outColor;
layout( location = 2 ) out float outRadius;
layout( location = 3 ) out vec3 outCenter;

void main() {
	const vec2 c[ 6 ] = vec2[ 6 ]( vec2( -1, -1 ), vec2( 1, -1 ), vec2( 1, 1 ), vec2( -1, -1 ), vec2( 1, 1 ), vec2( -1, 1 ) );
	uint idx	  = uint( gl_VertexIndex ) / 6u;
	vec2 q		  = c[ uint( gl_VertexIndex ) % 6u ];
	vec3 ctr	  = p[ idx ].posInvMass.xyz;
	float r		  = ( p[ idx ].velMat.w < -1.5 ) ? 0.0 : p[ idx ].prevRadius.w;
	vec3 wp		  = ctr + ( cam.camRight.xyz * q.x + cam.camUp.xyz * q.y ) * r;
	vec4 clp	  = cam.viewProj * vec4( wp, 1.0 );
	clp.z		  = clp.w - clp.z; // Reverse-Z for Violet's GREATER_OR_EQUAL depth buffer
	gl_Position	  = clp;
	outUV		  = q;
	outColor	  = p[ idx ].color.rgb;
	outRadius	  = r;
	outCenter	  = ctr;
}
