#ifndef VIOLET_WOOD_GLSL
#define VIOLET_WOOD_GLSL

#define sat( x ) clamp( x, 0.0, 1.0 )
#define S( a, b, c ) smoothstep( a, b, c )

float sum2( vec2 v ) {
	return dot( v, vec2( 1.0 ) );
}
float h31( vec3 p3 ) {
	p3 = fract( p3 * 0.1031 );
	p3 += dot( p3, p3.yzx + 333.3456 );
	return fract( sum2( p3.xy ) * p3.z );
}
float h21( vec2 p ) {
	return h31( p.xyx );
}
float n31( vec3 p ) {
	const vec3 s = vec3( 7.0, 157.0, 113.0 );
	vec3 ip = floor( p );
	p = fract( p );
	p = p * p * ( 3.0 - 2.0 * p );
	vec4 h = vec4( 0.0, s.yz, sum2( s.yz ) ) + dot( ip, s );
	h = mix( fract( sin( h ) * 43758.545 ), fract( sin( h + s.x ) * 43758.545 ), p.x );
	h.xy = mix( h.xz, h.yw, p.y );
	return mix( h.x, h.y, p.z );
}
float fbm( vec3 p, int octaves, float roughness ) {
	float sum = 0.0, amp = 1.0, tot = 0.0;
	roughness = sat( roughness );
	while ( octaves-- > 0 ) {
		sum += amp * n31( p );
		tot += amp;
		amp *= roughness;
		p *= 2.0;
	}
	return sum / tot;
}
float fbmDistorted( vec3 p ) {
	p += ( vec3( n31( p + vec3( 17.3, 41.9, 11.7 ) ), n31( p + vec3( 83.1, 19.4, 57.2 ) ), n31( p + vec3( 29.8, 73.6, 43.1 ) ) ) * 2.0 - 1.0 ) * 1.05;
	return fbm( p, 4, 0.5 );
}
float musgraveFbm( vec3 p, float octaves, float dimension, float lacunarity ) {
	float sum = 0.0, amp = 1.0, m = pow( lacunarity, -dimension );
	while ( octaves-- > 0.0 ) {
		float n = n31( p ) * 2.0 - 1.0;
		sum += n * amp;
		amp *= m;
		p *= lacunarity;
	}
	return sum;
}
float remap01( float f, float in1, float in2 ) {
	return sat( ( f - in1 ) / ( in2 - in1 ) );
}
vec3 matWood( vec3 p ) {
	float n1 = mix( fbmDistorted( p * vec3( 7.8, 1.17, 1.17 ) ), 1.0, 0.2 );
	float n2 = mix( musgraveFbm( vec3( n1 * 4.6 ), 4.0, 0.0, 2.5 ), n1, 0.85 );
	n2 *= 1.0 - S( 0.2, 1.0, musgraveFbm( p * vec3( 220.0, 6.0, 1.0 ), 2.0, 2.0, 2.5 ) ) * 0.22;
	return mix( mix( vec3( 0.03, 0.012, 0.003 ), vec3( 0.25, 0.11, 0.04 ), remap01( n2, 0.19, 0.56 ) ), vec3( 0.52, 0.32, 0.19 ), remap01( n2, 0.56, 1.0 ) );
}
#undef sat
#undef S
vec3 GetLuma( vec3 color ) {
	return vec3( dot( color, vec3( 0.299, 0.587, 0.114 ) ) );
}
#endif
