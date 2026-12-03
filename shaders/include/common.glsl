// =============================================================================
// common.glsl - Shared Constants, Type-Safe Saturate, Remap & Rotation Helpers
// =============================================================================
#ifndef VIOLET_COMMON_GLSL
#define VIOLET_COMMON_GLSL

#ifndef PI_DEFINED
#define PI_DEFINED
const float pi	   = 3.14159265358979323846f;
const float piHalf = pi * 0.5f;
const float tau	   = 2.0f * pi;
const float sqrtpi = 1.7724538509f;
#endif

float saturate( float x ) {
	return clamp( x, 0.0f, 1.0f );
}
vec2 saturate( vec2 x ) {
	return clamp( x, vec2( 0.0f ), vec2( 1.0f ) );
}
vec3 saturate( vec3 x ) {
	return clamp( x, vec3( 0.0f ), vec3( 1.0f ) );
}
vec4 saturate( vec4 x ) {
	return clamp( x, vec4( 0.0f ), vec4( 1.0f ) );
}

float remap( float value, float inLow, float inHigh, float outLow, float outHigh ) {
	return outLow + ( outHigh - outLow ) * ( value - inLow ) / ( inHigh - inLow );
}

float remapClamp( float value, float inLow, float inHigh, float outLow, float outHigh ) {
	return outLow + ( outHigh - outLow ) * saturate( ( value - inLow ) / ( inHigh - inLow ) );
}

float remapWrap( float value, float inLow, float inHigh, float outLow, float outHigh ) {
	return outLow + ( outHigh - outLow ) * mod( ( value - inLow ) / ( inHigh - inLow ), 1.0f );
}

mat2 rotate2D( float a ) {
	float c = cos( a ), s = sin( a );
	return mat2( c, s, -s, c );
}

mat3 rotate3D( float angle, vec3 axis ) {
	const vec3 a  = normalize( axis );
	const float s = sin( angle );
	const float c = cos( angle );
	const float r = 1.0f - c;
	return mat3( a.x * a.x * r + c, a.y * a.x * r + a.z * s, a.z * a.x * r - a.y * s, a.x * a.y * r - a.z * s, a.y * a.y * r + c,
		     a.z * a.y * r + a.x * s, a.x * a.z * r + a.y * s, a.y * a.z * r - a.x * s, a.z * a.z * r + c );
}

bool checkerBoard( float scale, vec3 p ) {
	return ( step( 0.0f, cos( scale * pi * p.x + piHalf ) * cos( scale * pi * p.y + piHalf ) * cos( scale * pi * p.z + piHalf ) ) == 0.0f );
}

#endif
