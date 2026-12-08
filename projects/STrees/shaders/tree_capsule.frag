#version 450

struct treeCapsule_t {
	vec4 aRadius;
	vec4 bRadius;
	vec4 colorA;
	vec4 colorB;
};

layout( set = 1, binding = 0 ) uniform cameraUBO_t {
	mat4 viewProj;
	vec4 camRight;
	vec4 camUp;
	vec4 eyePos;
}
cam;

layout( std430, set = 1, binding = 1 ) readonly buffer capsuleSSBO_t {
	treeCapsule_t capsules[];
};

layout( location = 0 ) in vec3 inWorldPos;
layout( location = 1 ) flat in uint inCapIdx;
layout( location = 0 ) out vec4 outColor;

vec4 intersectTaperedCapsule( vec3 ro, vec3 rd, vec3 pa, vec3 pb, float ra, float rb ) {
	vec3 ba	 = pb - pa;
	vec3 oa	 = ro - pa;
	vec3 ob	 = ro - pb;
	float rr = ra - rb;
	float m0 = dot( ba, ba );
	float m1 = dot( ba, oa );
	float m2 = dot( ba, rd );
	float m3 = dot( rd, oa );
	float m5 = dot( oa, oa );
	float m6 = dot( ob, rd );
	float m7 = dot( ob, ob );

	float d2 = m0 - rr * rr;
	float k2 = d2 - m2 * m2;
	float k1 = d2 * m3 - m1 * m2 + m2 * rr * ra;
	float k0 = d2 * m5 - m1 * m1 + m1 * rr * ra * 2.0 - m0 * ra * ra;

	float h = k1 * k1 - k0 * k2;
	if ( h >= 0.0 && abs( k2 ) > 1e-8 ) {
		float t = ( -sqrt( h ) - k1 ) / k2;
		float y = m1 - ra * rr + t * m2;
		if ( t > 0.0 && y > 0.0 && y < d2 ) {
			vec3 n = normalize( d2 * ( oa + t * rd ) - ba * y );
			return vec4( t, n );
		}
	}

	float h1    = m3 * m3 - m5 + ra * ra;
	float h2    = m6 * m6 - m7 + rb * rb;
	float tBest = 1e20;
	vec3 nBest  = vec3( 0.0, 1.0, 0.0 );
	if ( h1 > 0.0 && ra > 1e-6 ) {
		float t1 = -m3 - sqrt( h1 );
		if ( t1 > 0.0 && t1 < tBest ) {
			tBest = t1;
			nBest = ( oa + t1 * rd ) / ra;
		}
	}
	if ( h2 > 0.0 && rb > 1e-6 ) {
		float t2 = -m6 - sqrt( h2 );
		if ( t2 > 0.0 && t2 < tBest ) {
			tBest = t2;
			nBest = ( ob + t2 * rd ) / rb;
		}
	}
	if ( tBest < 1e19 ) return vec4( tBest, normalize( nBest ) );
	return vec4( -1.0 );
}

void main() {
	treeCapsule_t c = capsules[ inCapIdx ];
	vec3 ro		= cam.eyePos.xyz;
	vec3 rd		= normalize( inWorldPos - ro );

	vec4 hit = intersectTaperedCapsule( ro, rd, c.aRadius.xyz, c.bRadius.xyz, c.aRadius.w, c.bRadius.w );
	if ( hit.x <= 0.0 ) discard;

	vec3 hitPos = ro + rd * hit.x;
	vec3 n	    = normalize( hit.yzw );
	vec3 ba	    = c.bRadius.xyz - c.aRadius.xyz;
	float u	    = clamp( dot( hitPos - c.aRadius.xyz, ba ) / max( dot( ba, ba ), 1e-6 ), 0.0, 1.0 );

	vec3 baseCol = mix( c.colorA.rgb, c.colorB.rgb, u );
	float kind   = c.colorA.a;

	float grain = sin( u * 38.0 + dot( hitPos, vec3( 140.0, 45.0, 140.0 ) ) ) * 0.5 + 0.5;
	if ( kind < 1.5 ) {
		baseCol *= mix( 0.86, 1.12, grain );
	} else {
		baseCol *= mix( 0.90, 1.16, u * grain );
	}

	vec3 sunDir = normalize( vec3( 0.45, 0.82, 0.35 ) );
	float ndl   = max( dot( n, sunDir ), 0.0 );
	float rim   = pow( max( 1e-5, 1.0 - max( dot( n, -rd ), 0.0 ) ), 3.0 );
	vec3 lit    = baseCol * ( 0.34 + 0.78 * ndl ) + vec3( 0.14, 0.16, 0.12 ) * rim * ( kind > 1.5 ? 0.8 : 0.25 );

	vec4 clipPos = cam.viewProj * vec4( hitPos, 1.0 );
	gl_FragDepth = clamp( ( clipPos.w - clipPos.z ) / clipPos.w, 0.0001, 0.9999 );
	outColor     = vec4( lit, 1.0 );
}
