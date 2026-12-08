#version 450

struct leafVert_t {
	vec4 posU;
	vec4 normalV;
	vec4 colorKind;
};

layout( set = 1, binding = 0 ) uniform cameraUBO_t {
	mat4 viewProj;
	vec4 camRight;
	vec4 camUp;
	vec4 eyePos;
}
cam;

layout( std430, set = 1, binding = 1 ) readonly buffer leafSSBO_t {
	leafVert_t verts[];
};

layout( push_constant ) uniform PC {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;
layout( location = 0 ) out vec3 outWorldPos;
layout( location = 1 ) out vec3 outNormal;
layout( location = 2 ) out vec3 outColor;
layout( location = 3 ) out vec2 outLeafUV;

void main() {
	leafVert_t v = verts[ gl_VertexIndex ];
	outWorldPos  = v.posU.xyz;
	outNormal    = v.normalV.xyz;
	outColor     = v.colorKind.rgb;
	outLeafUV    = vec2( v.posU.w, v.normalV.w );
	vec3 wp	     = v.posU.xyz;
	float t	     = float( pc.frame ) * 0.045;
	float lenF   = clamp( v.colorKind.a * 55.0, 0.35, 3.2 );
	float bend   = v.normalV.w * v.normalV.w * lenF;
	float freq   = 1.0 / sqrt( max( 0.5, lenF ) );
	wp.x += sin( t * freq + wp.x * 9.0 + wp.z * 7.0 ) * 0.0045 * bend;
	wp.z += cos( t * 0.85 * freq + wp.z * 8.0 ) * 0.0035 * bend;
	outWorldPos = wp;
	vec4 clp    = cam.viewProj * vec4( wp, 1.0 );
	clp.z	    = clp.w - clp.z;
	gl_Position = clp;
}
