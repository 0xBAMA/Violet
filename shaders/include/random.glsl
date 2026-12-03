// =============================================================================
// random.glsl - GPU PRNGs (Wang, PCG, Weyl) & 2D/3D Distribution Samplers
// =============================================================================
#ifndef VIOLET_RANDOM_GLSL
#define VIOLET_RANDOM_GLSL

#include "common.glsl"

uint seed = 0u;
uint wangHash() {
	seed = uint( seed ^ 61u ) ^ uint( seed >> 16u );
	seed *= 9u;
	seed = seed ^ ( seed >> 4u );
	seed *= 0x27d4eb2du;
	seed = seed ^ ( seed >> 15u );
	return seed;
}

float normalizedRandomFloat() {
	return float( wangHash() ) / 4294967296.0f;
}

uint rng_state = 0u;
uint PCGHash() {
	rng_state  = rng_state * 747796405u + 2891336453u;
	uint state = rng_state;
	uint word  = ( ( state >> ( ( state >> 28u ) + 4u ) ) ^ state ) * 277803737u;
	return ( word >> 22u ) ^ word;
}

vec2 getWeylOffset( int sampleNumber ) {
	return fract( float( sampleNumber ) * vec2( 0.754877669f, 0.569840296f ) );
}

#define rFloat() normalizedRandomFloat()
#define rFloatN() normalDistributionRand()
#define rFloat2() vec2( normalizedRandomFloat(), normalizedRandomFloat() )
#define rFloatN2() normalDistributionRand2()

vec3 randomUnitVector() {
	float z = normalizedRandomFloat() * 2.0f - 1.0f;
	float a = normalizedRandomFloat() * tau;
	float r = sqrt( max( 0.0f, 1.0f - z * z ) );
	return vec3( r * cos( a ), r * sin( a ), z );
}

vec2 randomInUnitDisk() {
	return randomUnitVector().xy;
}

vec2 normalDistributionRand2() {
	float u1 = max( normalizedRandomFloat(), 1e-7f );
	float u2 = normalizedRandomFloat();
	return sqrt( -2.0f * log( u1 ) ) * vec2( cos( tau * u2 ), sin( tau * u2 ) );
}

float normalDistributionRand() {
	return normalDistributionRand2().x;
}

vec3 cosWeightedRandomHemisphereDirection( const vec3 n ) {
	vec2 rv2 = rFloat2();
	vec3 up	 = ( abs( n.y ) < 0.999f ) ? vec3( 0.0f, 1.0f, 0.0f ) : vec3( 1.0f, 0.0f, 0.0f );
	vec3 uu	 = normalize( cross( n, up ) );
	vec3 vv	 = cross( uu, n );
	float ra = sqrt( rv2.y );
	float rx = ra * cos( tau * rv2.x );
	float ry = ra * sin( tau * rv2.x );
	float rz = sqrt( max( 0.0f, 1.0f - rv2.y ) );
	return normalize( rx * uu + ry * vv + rz * n );
}

vec2 randCircle( float rand1, float rand2 ) {
	float u = tau * rand1;
	float v = sqrt( rand2 );
	return v * vec2( cos( u ), sin( u ) );
}
vec2 randCircle( vec2 rng ) {
	return randCircle( rng.x, rng.y );
}
vec2 circleOffset() {
	return randCircle( normalizedRandomFloat(), normalizedRandomFloat() );
}

float sdHexagon( vec2 p, float s, float r ) {
	const vec3 k = vec3( -0.866025404f, 0.5f, 0.577350269f );
	p	     = abs( p );
	p -= 2.0f * min( dot( k.xy, p ), 0.0f ) * k.xy;
	p -= vec2( clamp( p.x, -k.z * s, k.z * s ), s );
	return length( p ) * sign( p.y ) - r;
}

vec2 uniformSampleHexagon( vec2 u ) {
	u	= 2.0f * u - 1.0f;
	float a = sqrt( 3.0f ) - sqrt( max( 0.0f, 3.0f - 2.25f * abs( u.x ) ) );
	return vec2( sign( u.x ) * a, u.y * ( 1.0f - a / sqrt( 3.0f ) ) );
}
vec2 uniformSampleHexagon() {
	return uniformSampleHexagon( rFloat2() );
}

vec2 randHeart( float rand1, float rand2 ) {
	vec2 c = randCircle( rand1, rand2 );
	c      = mat2( 1.0f, 1.0f, -0.577f, 0.577f ) * c;
	if ( c.x < 0.0f ) c.y = -c.y;
	return c;
}
vec2 heartOffset() {
	return randHeart( normalizedRandomFloat(), normalizedRandomFloat() );
}

vec2 randRose( float n, float rand1, float rand2 ) {
	float u	    = pi * rand1;
	float v	    = sqrt( rand2 );
	float ui    = pi / n * floor( 2.0f * n / pi * u );
	float uf    = mod( u, pi / ( 2.0f * n ) ) - pi / ( 4.0f * n );
	float theta = 0.0f;
	for ( int iter = 0; iter < 9; iter++ ) {
		float cdf = 0.5f * theta + sin( 2.0f * n * theta ) / ( 4.0f * n );
		float pdf = 0.5f + 0.5f * cos( 2.0f * n * theta );
		theta -= ( cdf - uf ) / max( pdf, 1e-6f );
	}
	theta = ui + theta;
	return v * cos( n * theta ) * vec2( cos( theta ), sin( theta ) );
}
vec2 triRose() {
	return randRose( 3.0f, normalizedRandomFloat(), normalizedRandomFloat() );
}
vec2 quintRose() {
	return randRose( 5.0f, normalizedRandomFloat(), normalizedRandomFloat() );
}

vec2 randConcentric( float r0, float r1, float rand1, float rand2 ) {
	float u = tau * rand1;
	float v = sqrt( mix( r0 * r0, r1 * r1, rand2 ) );
	return v * vec2( cos( u ), sin( u ) );
}
vec2 ringBokeh() {
	return randConcentric( 0.6f, 1.1f, normalizedRandomFloat(), normalizedRandomFloat() );
}

vec2 randPolygon( float n, float rand1, float rand2 ) {
	float u	 = n * rand1;
	float ui = floor( u );
	float uf = fract( u );
	vec2 v0	 = vec2( cos( tau * ui / n ), sin( tau * ui / n ) );
	vec2 v1	 = vec2( cos( tau * ( ui + 1.0f ) / n ), sin( tau * ( ui + 1.0f ) / n ) );
	return sqrt( rand2 ) * mix( v0, v1, uf );
}

vec2 randStar( float n, float rand1, float rand2 ) {
	float u	 = n * rand1;
	float ui = floor( u );
	float uf = fract( u );
	vec2 v0	 = vec2( cos( tau * ui / n ), sin( tau * ui / n ) );
	vec2 v1	 = vec2( cos( tau * ( ui + 1.0f ) / n ), sin( tau * ( ui + 1.0f ) / n ) );
	return ( v0 * rand2 + v1 * uf ) / ( n * sin( tau / n ) / pi );
}

vec2 rndDiscCauchy() {
	vec2 h = rFloat2() * vec2( tau, piHalf );
	return tan( h.y ) * vec2( sin( h.x ), cos( h.x ) );
}

vec3 randomCauchyVector() {
	float z = normalizedRandomFloat() * 2.0f - 1.0f;
	float a = normalizedRandomFloat() * tau;
	float r = tan( normalizedRandomFloat() * 0.9f * piHalf );
	return vec3( r * cos( a ), r * sin( a ), z * r );
}

#endif
