#version 450
struct spherePoint_t {
	vec4 posRadius;
	vec4 colorAlpha;
};
layout( set = 1, binding = 0, std430 ) readonly buffer SphereBuffer {
	spherePoint_t points[];
};
layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;
layout( location = 0 ) out vec2 outQuadUV;
layout( location = 1 ) out vec4 outColorAlpha;
layout( location = 2 ) out float outDepthRadius;
void main() {
	const vec2 c[ 6 ] = vec2[ 6 ]( vec2( -1, -1 ), vec2( 1, -1 ), vec2( 1, 1 ), vec2( -1, -1 ), vec2( 1, 1 ), vec2( -1, 1 ) );
	spherePoint_t sp  = points[ gl_InstanceIndex ];
	vec2 q		  = c[ gl_VertexIndex ];
	float d		  = clamp( 0.50 - sp.posRadius.z * 0.22, 0.15, 0.85 );
	float s		  = 1.0 / max( 0.45, 1.35 + sp.posRadius.z * 0.55 );
	float r		  = sp.posRadius.w * s;
	float ar	  = float( pc.param0 ) / max( 1.0, float( pc.param1 ) );
	gl_Position	  = vec4( vec2( sp.posRadius.x * s / ar, sp.posRadius.y * s ) + vec2( q.x * r / ar, q.y * r ), d, 1.0 );
	outQuadUV	  = q;
	outColorAlpha	  = sp.colorAlpha;
	outDepthRadius	  = r * 0.22;
}
