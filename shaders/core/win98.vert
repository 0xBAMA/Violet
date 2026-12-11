#version 450
struct win98Quad_t {
	vec4 rectPx; // x, y, w, h in screen pixels
	vec4 color;  // r, g, b, a
	uvec4 meta;  // x = style/spriteId, y = pickId, z = gradMode (0=none, 1=linearX, 2=linearY, 3=radial), w = flags
};

layout( set = 1, binding = 0, std430 ) readonly buffer QuadBuffer {
	win98Quad_t quads[];
};

layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0; // screenW | (screenH << 16)
	uint param1;
}
pc;

layout( location = 0 ) out vec2 outLocalUV;
layout( location = 1 ) out vec4 outColor;
layout( location = 2 ) flat out uvec4 outMeta;
layout( location = 3 ) flat out vec2 outSizePx;

void main() {
	const vec2 c[ 6 ] = vec2[ 6 ]( vec2( 0, 0 ), vec2( 1, 0 ), vec2( 1, 1 ), vec2( 0, 0 ), vec2( 1, 1 ), vec2( 0, 1 ) );
	win98Quad_t q	  = quads[ gl_InstanceIndex ];
	vec2 uv		  = c[ gl_VertexIndex ];
	float sw	  = max( 1.0, float( pc.param0 & 0xFFFFu ) );
	float sh	  = max( 1.0, float( ( pc.param0 >> 16u ) & 0xFFFFu ) );
	vec2 px		  = q.rectPx.xy + uv * q.rectPx.zw;
	vec2 ndc	  = ( px / vec2( sw, sh ) ) * 2.0 - 1.0;
	gl_Position	  = vec4( ndc, 0.02, 1.0 );
	outLocalUV	  = uv;
	outColor	  = q.color;
	outMeta		  = q.meta;
	outSizePx	  = q.rectPx.zw;
}
