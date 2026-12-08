#version 450
layout( set = 1, binding = 0 ) uniform CameraUBO {
	mat4 viewProj;
	vec4 camRight;
	vec4 camUp;
	vec4 eyePos;
}
cam;
layout( location = 0 ) in vec2 inUV;
layout( location = 1 ) in vec3 inColor;
layout( location = 2 ) in float inRadius;
layout( location = 3 ) in vec3 inCenter;
layout( location = 0 ) out vec4 outFragColor;

void main() {
	float r2 = dot( inUV, inUV );
	if ( r2 > 1.0 ) discard;
	float z	     = sqrt( 1.0 - r2 );
	vec3 toEye   = normalize( cam.eyePos.xyz - inCenter );
	vec3 n	     = normalize( cam.camRight.xyz * inUV.x + cam.camUp.xyz * inUV.y + toEye * z );
	vec3 wp	     = inCenter + n * inRadius;
	vec4 clp     = cam.viewProj * vec4( wp, 1.0 );
	gl_FragDepth = clamp( ( clp.w - clp.z ) / clp.w, 0.0001, 0.9999 );
	vec3 sun     = normalize( vec3( 0.45, 0.85, 0.35 ) );
	float ndl    = max( dot( n, sun ), 0.0 );
	float ao     = clamp( 0.55 + ( inCenter.y + 0.5 ) * 0.55, 0.35, 1.1 );
	vec3 lit     = inColor * ( vec3( 0.26, 0.28, 0.34 ) + vec3( 1.05, 0.98, 0.88 ) * ndl ) * ao;
	outFragColor = vec4( sqrt( clamp( lit, 0.0, 1.0 ) ), 1.0 );
}
