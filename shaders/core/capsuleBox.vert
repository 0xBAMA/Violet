#version 450
struct capsuleParam_t {
	vec4 aRadius;
	vec4 bPick;
	vec4 colorAlpha;
	vec4 colorB;
};
layout( set = 1, binding = 0, std430 ) readonly buffer ParamBuffer {
	capsuleParam_t params[];
};
layout( set = 1, binding = 1, std430 ) readonly buffer TransformBuffer {
	mat4 transforms[];
};
layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;

layout( location = 0 ) flat out uint outIndex;
layout( location = 1 ) out vec3 outWorldPos;
layout( location = 2 ) out vec2 outViewportUV;

vec3 cubeVert( uint i ) {
	const vec3 p[ 8 ] = vec3[ 8 ]( vec3( -1, -1, -1 ), vec3( 1, -1, -1 ), vec3( 1, 1, -1 ), vec3( -1, 1, -1 ), vec3( -1, -1, 1 ),
				       vec3( 1, -1, 1 ), vec3( 1, 1, 1 ), vec3( -1, 1, 1 ) );
	const uint idx[ 36 ] =
	    uint[ 36 ]( 0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4, 2, 3, 7, 2, 7, 6, 0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5 );
	return p[ idx[ i ] ];
}

vec2 hash2( uint s ) {
	s = ( s ^ 61u ) ^ ( s >> 16u );
	s *= 9u;
	s = s ^ ( s >> 4u );
	s *= 0x27d4eb2du;
	s	= s ^ ( s >> 15u );
	uint s2 = s * 747796405u + 2891336453u;
	return vec2( float( s ) / 4294967296.0, float( s2 ) / 4294967296.0 );
}

vec2 sampleDisk( vec2 u ) {
	float r = sqrt( u.x );
	float a = 6.2831853 * u.y;
	return vec2( r * cos( a ), r * sin( a ) );
}

void main() {
	uint capIdx	 = uint( gl_VertexIndex ) / 36u;
	uint vertIdx	 = uint( gl_VertexIndex ) % 36u;
	vec3 cv		 = cubeVert( vertIdx );
	vec4 hp		 = transforms[ capIdx ] * vec4( cv, 1.0 );
	vec3 worldPos	 = hp.xyz / hp.w;
	capsuleParam_t p = params[ capIdx ];

	float w	 = float( pc.param0 & 0xFFFFu );
	float h	 = max( 1.0, float( ( pc.param0 >> 16u ) & 0xFFFFu ) );
	float ar = w / h;
	float d	 = clamp( 0.50 - worldPos.z * 0.22, 0.001, 0.999 );
	float s	 = 1.0 / max( 0.45, 1.35 + worldPos.z * 0.55 );

	float aperture = float( pc.param1 & 0xFFFFu ) / 65535.0 * 0.25;
	float focusZ   = ( float( ( pc.param1 >> 16u ) & 0xFFFFu ) / 65535.0 ) * 2.0 - 1.0;
	float midZ     = 0.5 * ( p.aRadius.z + p.bPick.z );
	vec2 lens      = sampleDisk( hash2( pc.frame * 747796405u + 2891336453u ) );
	vec2 aa	       = ( hash2( pc.frame * 277803737u + 0x85EBCA6Bu ) - 0.5 ) / vec2( max( 1.0, w ), h );
	float coc      = ( midZ - focusZ ) * aperture;
	vec2 jitter    = vec2( ( lens.x * coc ) / ar, lens.y * coc ) + aa;

	gl_Position   = vec4( worldPos.x * s / ar + jitter.x, worldPos.y * s + jitter.y, d, 1.0 );
	outIndex      = capIdx;
	outWorldPos   = worldPos.xyz;
	outViewportUV = gl_Position.xy * 0.5 + 0.5;
}
