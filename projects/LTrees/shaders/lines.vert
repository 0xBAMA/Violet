#version 450

layout( set = 1, binding = 0 ) uniform CameraUBO {
	mat4 viewProj;
	vec4 sunDirAndTime;
}
cam;

struct lineVert_t {
	vec4 pos;
	vec4 color;
};

layout( set = 1, binding = 1, std430 ) readonly buffer LineBuffer {
	lineVert_t verts[];
};

layout( location = 0 ) out vec4 outColor;

void main() {
	lineVert_t v = verts[ gl_VertexIndex ];
	vec4 clip    = cam.viewProj * vec4( v.pos.xyz, 1.0 );
	clip.z	     = clip.w - clip.z;
	gl_Position  = clip;
	outColor     = v.color;
}
