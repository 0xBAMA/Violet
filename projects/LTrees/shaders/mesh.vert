#version 450

layout( set = 1, binding = 0 ) uniform CameraUBO {
	mat4 viewProj;
	mat4 lightViewProj;
	vec4 sunDirAndTime;
}
cam;

struct vertex_t {
	vec4 pos;
	vec4 normal;
	vec4 color;
};

layout( set = 1, binding = 1, std430 ) readonly buffer VertexBuffer {
	vertex_t verts[];
};

layout( location = 0 ) out vec3 outNormal;
layout( location = 1 ) out vec3 outColor;
layout( location = 2 ) out vec3 outWorldPos;
layout( location = 3 ) out float outFlag;

void main() {
	vertex_t v = verts[ gl_VertexIndex ];
	vec3 wp	   = v.pos.xyz;
	if ( v.normal.w > 0.0001 ) {
		float t = cam.sunDirAndTime.w * 12.0;
		float w = v.normal.w * 0.0028;
		float g = sin( t * 1.45 + wp.x * 7.5 + wp.z * 6.2 ) + 0.45 * cos( t * 3.1 + wp.y * 16.0 );
		float c = cos( t * 1.15 + wp.z * 7.5 - wp.x * 5.8 );
		wp += vec3( g * w, -abs( g ) * w * 0.22, c * w );
	}
	vec4 clip   = cam.viewProj * vec4( wp, 1.0 );
	clip.z	    = clip.w - clip.z;
	gl_Position = clip;
	outNormal   = v.normal.xyz;
	outColor    = v.color.xyz;
	outWorldPos = wp;
	outFlag	    = ( v.normal.w > 0.0 ) ? 1.0 : v.normal.w;
}
