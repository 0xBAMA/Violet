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
layout( location = 3 ) flat out uint outPickId;
layout( location = 4 ) out float outDepthFactor;
layout( location = 5 ) flat out uint outTexId;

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
	const vec2 c[ 6 ] = vec2[ 6 ]( vec2( -1, -1 ), vec2( 1, -1 ), vec2( 1, 1 ), vec2( -1, -1 ), vec2( 1, 1 ), vec2( -1, 1 ) );
	spherePoint_t sp  = points[ gl_InstanceIndex ];
	vec2 q		  = c[ gl_VertexIndex ];
	bool extZ	  = ( sp.posRadius.z > 0.0 && sp.posRadius.z < 1.0 );
	float d		  = extZ ? sp.posRadius.z : clamp( 0.50 - sp.posRadius.z * 0.22, 0.15, 0.85 );
	float s		  = extZ ? ( 1.0 / 1.35 ) : ( 1.0 / max( 0.45, 1.35 + sp.posRadius.z * 0.55 ) );
	float r		  = abs( sp.posRadius.w ) * s;
	float ar	  = float( pc.param0 & 0xFFFFu ) / max( 1.0, float( ( pc.param0 >> 16u ) & 0xFFFFu ) );

	float aperture = float( pc.param1 & 0xFFFFu ) / 65535.0 * 0.25;
	float focusZ   = ( float( ( pc.param1 >> 16u ) & 0xFFFFu ) / 65535.0 ) * 2.0 - 1.0;
	vec2 lens      = sampleDisk( hash2( pc.frame * 747796405u + 2891336453u ) );
	vec2 aa	       = ( hash2( pc.frame * 277803737u + 0x85EBCA6Bu ) - 0.5 ) /
		  vec2( max( 1.0, float( pc.param0 & 0xFFFFu ) ), max( 1.0, float( ( pc.param0 >> 16u ) & 0xFFFFu ) ) );
	float coc   = extZ ? 0.0 : ( sp.posRadius.z - focusZ ) * aperture;
	vec2 jitter = vec2( ( lens.x * coc ) / ar, lens.y * coc ) + aa;

	gl_Position    = vec4( vec2( sp.posRadius.x * s / ar, sp.posRadius.y * s ) + jitter + vec2( q.x * r / ar, q.y * r ), d, 1.0 );
	outQuadUV      = q;
	outColorAlpha  = sp.colorAlpha;
	outDepthRadius = r * 0.22;
	outPickId      = uint( gl_InstanceIndex ) + 1u;
	outDepthFactor = extZ ? 1.0 : clamp( pow( clamp( 1.0 - sp.posRadius.z * 0.65, 0.08, 1.25 ), 1.45 ), 0.08, 1.25 );
	outTexId       = ( sp.posRadius.w < 0.0 ) ? pc.wangSeed : 0xFFFFFFFFu;
}
