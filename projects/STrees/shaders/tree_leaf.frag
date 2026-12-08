#version 450

layout( set = 1, binding = 0 ) uniform cameraUBO_t {
	mat4 viewProj;
	vec4 camRight;
	vec4 camUp;
	vec4 eyePos;
}
cam;

layout( location = 0 ) in vec3 inWorldPos;
layout( location = 1 ) in vec3 inNormal;
layout( location = 2 ) in vec3 inColor;
layout( location = 3 ) in vec2 inLeafUV;
layout( location = 0 ) out vec4 outColor;

void main() {
	vec3 viewDir = normalize( cam.eyePos.xyz - inWorldPos );
	vec3 n	     = normalize( inNormal );
	if ( dot( n, viewDir ) < 0.0 ) n = -n;

	float midrib = exp( -abs( inLeafUV.x ) * 16.0 );
	float veins  = pow( max( 0.0, sin( ( inLeafUV.y - abs( inLeafUV.x ) * 0.45 ) * 36.0 ) ), 4.0 );
	vec3 col     = inColor * mix( 0.92, 1.18, clamp( midrib * 0.65 + veins * 0.35, 0.0, 1.0 ) );

	vec3 sunDir	   = normalize( vec3( 0.45, 0.82, 0.35 ) );
	float ndl	   = max( dot( n, sunDir ), 0.0 );
	float translucency = pow( max( dot( -viewDir, sunDir ), 0.0 ), 3.0 ) * 0.32;
	vec3 lit	   = col * ( 0.38 + 0.72 * ndl ) + vec3( 0.24, 0.42, 0.12 ) * translucency;
	outColor	   = vec4( lit, 1.0 );
}
