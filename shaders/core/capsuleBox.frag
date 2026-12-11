#version 450
struct capsuleParam_t {
	vec4 aRadius; // xyz = pointA, w = radiusA
	vec4 bPick;   // xyz = pointB, w = floatBits(pickId)
	vec4 colorAlpha;
	vec4 colorB;
};
layout( set = 1, binding = 0, std430 ) readonly buffer ParamBuffer {
	capsuleParam_t params[];
};
layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0;
	uint param1;
}
pc;

layout( location = 0 ) flat in uint inIndex;
layout( location = 1 ) in vec3 inWorldPos;
layout( location = 2 ) in vec2 inViewportUV;
layout( location = 0 ) out vec4 outFragColor;
layout( location = 1 ) out uvec2 outPickId;

// Exact entry-root ray - round-cone (capped tapered capsule) intersection
float iRoundCone( vec3 ro, vec3 rd, out vec3 normal, vec3 pa, vec3 pb, float ra, float rb ) {
	vec3 seg  = pb - pa;
	float len = length( seg );
	vec3 oa	  = ro - pa;

	float bestT = 1e20;
	vec3 bestN  = vec3( 0.0 );

	// 1. Spherical end-cap A at pa with radius ra
	{
		float b = dot( rd, oa );
		float c = dot( oa, oa ) - ra * ra;
		float h = b * b - c;
		if ( h >= 0.0 ) {
			float t = -b - sqrt( h );
			if ( t > 0.0 && t < bestT ) {
				bestT = t;
				bestN = normalize( oa + t * rd );
			}
		}
	}

	// 2. Spherical end-cap B at pb with radius rb
	{
		vec3 ob = ro - pb;
		float b = dot( rd, ob );
		float c = dot( ob, ob ) - rb * rb;
		float h = b * b - c;
		if ( h >= 0.0 ) {
			float t = -b - sqrt( h );
			if ( t > 0.0 && t < bestT ) {
				bestT = t;
				bestN = normalize( ob + t * rd );
			}
		}
	}

	// 3. Tapered frustum body along unit axis ba (strictly entry root: a*t + b < 0)
	if ( len > 1e-6 ) {
		vec3 ba	    = seg / len;
		float slope = ( rb - ra ) / len;
		float bard  = dot( ba, rd );
		float baoa  = dot( ba, oa );

		vec3 rdPerp = rd - ba * bard;
		vec3 oaPerp = oa - ba * baoa;

		float a	 = dot( rdPerp, rdPerp ) - slope * slope * bard * bard;
		float r0 = ra + slope * baoa;
		float b	 = dot( rdPerp, oaPerp ) - slope * r0 * bard;
		float c	 = dot( oaPerp, oaPerp ) - r0 * r0;

		if ( abs( a ) > 1e-8 ) {
			float h = b * b - a * c;
			if ( h >= 0.0 ) {
				float sq	 = sqrt( h );
				float roots[ 2 ] = float[ 2 ]( ( -b - sq ) / a, ( -b + sq ) / a );
				for ( int k = 0; k < 2; ++k ) {
					float t = roots[ k ];
					// Must enter from outside (df/dt = 2*(a*t + b) < 0) and lie within [0, len]
					if ( t > 0.0 && t < bestT && ( a * t + b ) < 0.0 ) {
						float y = baoa + t * bard;
						if ( y >= 0.0 && y <= len ) {
							vec3 pLocal = ( oa + t * rd ) - ba * y;
							float rAtY  = ra + slope * y;
							bestT	    = t;
							bestN	    = normalize( pLocal - ba * ( slope * rAtY ) );
						}
					}
				}
			}
		}
	}

	if ( bestT < 1e19 ) {
		normal = bestN;
		return bestT;
	}
	return -1.0;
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
	float w	       = float( pc.param0 & 0xFFFFu );
	float h	       = max( 1.0, float( ( pc.param0 >> 16u ) & 0xFFFFu ) );
	float ar       = w / h;
	float aperture = float( pc.param1 & 0xFFFFu ) / 65535.0 * 0.25;
	float focusZ   = ( float( ( pc.param1 >> 16u ) & 0xFFFFu ) / 65535.0 ) * 2.0 - 1.0;

	capsuleParam_t p = params[ inIndex ];
	float midZ	 = 0.5 * ( p.aRadius.z + p.bPick.z );
	vec2 lens	 = sampleDisk( hash2( pc.frame * 747796405u + 2891336453u ) );
	vec2 aa		 = ( hash2( pc.frame * 277803737u + 0x85EBCA6Bu ) - 0.5 ) / vec2( max( 1.0, w ), h );
	float coc	 = ( midZ - focusZ ) * aperture;
	vec2 jitter	 = vec2( ( lens.x * coc ) / ar, lens.y * coc ) + aa;

	vec2 ndc = inViewportUV * 2.0 - 1.0 - jitter;
	vec3 ro	 = vec3( ndc.x * ar * 0.25, ndc.y * 0.25, -2.0 );
	vec3 rd	 = normalize( vec3( ndc.x * ar * 0.55, ndc.y * 0.55, 1.0 ) );

	vec3 nrm    = vec3( 0.0 );
	float rA    = p.aRadius.w;
	float rB    = ( p.colorAlpha.a > 0.0 ) ? p.colorAlpha.a : rA;
	float alpha = clamp( p.colorB.a, 0.0, 1.0 );
	if ( alpha <= 0.001 ) discard;
	if ( alpha < 0.999 ) {
		const float bayer4[ 16 ] =
		    float[ 16 ]( 0.0 / 16.0, 8.0 / 16.0, 2.0 / 16.0, 10.0 / 16.0, 12.0 / 16.0, 4.0 / 16.0, 14.0 / 16.0, 6.0 / 16.0, 3.0 / 16.0,
				 11.0 / 16.0, 1.0 / 16.0, 9.0 / 16.0, 15.0 / 16.0, 7.0 / 16.0, 13.0 / 16.0, 5.0 / 16.0 );
		ivec2 bp = ivec2( gl_FragCoord.xy ) & 3;
		if ( alpha <= bayer4[ bp.y * 4 + bp.x ] ) discard;
	}

	float t = iRoundCone( ro, rd, nrm, p.aRadius.xyz, p.bPick.xyz, rA, rB );
	if ( t < 0.0 ) discard;

	vec3 hitPos	 = ro + t * rd;
	gl_FragDepth	 = clamp( 0.50 - hitPos.z * 0.22, 0.001, 0.999 );
	float depthShade = clamp( pow( clamp( 1.0 - hitPos.z * 0.65, 0.08, 1.25 ), 1.45 ), 0.08, 1.25 );
	vec3 viewDir	 = normalize( -rd );
	float ndotv	 = clamp( dot( nrm, viewDir ), 0.0, 1.0 );
	vec3 lightDir	 = normalize( vec3( -0.45, -0.65, -0.60 ) );
	vec3 halfVec	 = normalize( lightDir + viewDir );
	float rMax	 = max( rA, rB );
	float thickMask	 = smoothstep( 0.0020, 0.0055, rMax );
	float diff	 = mix( 0.85, 0.42 + 0.58 * max( dot( nrm, lightDir ), 0.0 ), thickMask );
	float spec	 = pow( max( dot( nrm, halfVec ), 0.0 ), 32.0 ) * 0.28 * smoothstep( 0.12, 0.42, ndotv ) * thickMask;
	outFragColor	 = vec4( ( p.colorAlpha.rgb * diff + vec3( spec ) ) * depthShade, alpha );
	outPickId	 = uvec2( floatBitsToUint( p.bPick.w ), 0u );
}
