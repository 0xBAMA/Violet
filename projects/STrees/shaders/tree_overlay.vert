#version 450
struct lineVert_t {
	vec4 pos;
	vec4 color;
};
layout( std430, set = 1, binding = 0 ) readonly buffer Lines {
	lineVert_t v[];
};
layout( push_constant ) uniform PC {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;
layout( set = 1, binding = 1 ) uniform CameraUBO {
	mat4 viewProj;
	vec4 camRight;
	vec4 camUp;
	vec4 eyePos;
}
cam;
layout( location = 0 ) out vec4 vColor;
void main() {
	lineVert_t lv = v[ gl_VertexIndex ];
	vColor	      = lv.color;
	vec4 clp      = cam.viewProj * vec4( lv.pos.xyz, 1.0 );
	clp.z	      = clp.w - clp.z;
	gl_Position   = clp;
}
