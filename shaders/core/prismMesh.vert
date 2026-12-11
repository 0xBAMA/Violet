#version 450
struct prismParam_t {
	vec4 v0Height;
	vec4 v1TexId;
	vec4 v2Pick;
	vec4 uv01;
	vec4 uv2Scale;
	vec4 colorAmp;
};

layout( set = 1, binding = 0, std430 ) readonly buffer PrismBuffer {
	prismParam_t prisms[];
};

layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;

layout( location = 0 ) flat out uint outIndex;

void main() {
	uint prismIdx	= uint( gl_VertexIndex ) / 24u;
	uint vertIdx	= uint( gl_VertexIndex ) % 24u;
	prismParam_t pr = prisms[ prismIdx ];

	float flip   = ( pr.colorAmp.a < 0.0 ) ? -1.0 : 1.0;
	vec3 b0	     = pr.v0Height.xyz;
	vec3 b1	     = pr.v1TexId.xyz;
	vec3 b2	     = pr.v2Pick.xyz;
	vec3 faceNrm = normalize( cross( b1 - b0, b2 - b0 ) ) * flip;
	vec3 extrude = faceNrm * pr.v0Height.w;

	vec3 corners[ 6 ]    = vec3[ 6 ]( b0, b1, b2, b0 + extrude, b1 + extrude, b2 + extrude );
	const uint idx[ 24 ] = uint[ 24 ]( 0, 2, 1, 3, 4, 5, 0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4, 2, 0, 3, 2, 3, 5 );

	vec3 worldPos = corners[ idx[ vertIdx ] ];
	float w	      = float( pc.param0 & 0xFFFFu );
	float h	      = max( 1.0, float( ( pc.param0 >> 16u ) & 0xFFFFu ) );
	float ar      = w / h;
	float d	      = clamp( 0.50 - worldPos.z * 0.22, 0.001, 0.999 );
	float s	      = 1.0 / max( 0.25, 1.35 + worldPos.z * 0.55 );

	gl_Position = vec4( worldPos.x * s / ar, worldPos.y * s, d, 1.0 );
	outIndex    = prismIdx;
}
