#version 450
struct lineVert_t {
	vec4 pos;
	vec4 color;
};
layout( set = 1, binding = 0, std430 ) readonly buffer LineBuffer {
	lineVert_t verts[];
};
layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;
layout( location = 0 ) out vec4 outColor;
layout( location = 1 ) flat out uint outPickId;

void main() {
	lineVert_t v	 = verts[ gl_VertexIndex ];
	float d		 = clamp( 0.50 - v.pos.z * 0.22, 0.10, 0.90 );
	float s		 = 1.0 / max( 0.45, 1.35 + v.pos.z * 0.55 );
	float ar	 = float( pc.param0 ) / max( 1.0, float( pc.param1 ) );
	gl_Position	 = vec4( v.pos.x * s / ar, v.pos.y * s, d, 1.0 );
	float depthShade = clamp( pow( clamp( 1.0 - v.pos.z * 0.65, 0.08, 1.25 ), 1.45 ), 0.08, 1.25 );
	outColor	 = vec4( v.color.rgb * depthShade, v.color.a );
	outPickId	 = floatBitsToUint( v.pos.w );
}
