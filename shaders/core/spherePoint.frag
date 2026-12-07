#version 450
layout( location = 0 ) in vec2 inQuadUV;
layout( location = 1 ) in vec4 inColorAlpha;
layout( location = 2 ) in float inDepthRadius;
layout( location = 0 ) out vec4 outFragColor;
float bayer4x4( ivec2 p ) {
	const int m[ 16 ] = int[ 16 ]( 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 );
	return ( float( m[ ( p.y & 3 ) * 4 + ( p.x & 3 ) ] ) + 0.5 ) / 16.0;
}
void main() {
	float r2 = dot( inQuadUV, inQuadUV );
	if ( r2 > 1.0 || inColorAlpha.a < bayer4x4( ivec2( gl_FragCoord.xy ) ) ) discard;
	float z	     = sqrt( 1.0 - r2 );
	gl_FragDepth = clamp( gl_FragCoord.z + z * inDepthRadius, 0.001, 0.999 );
	vec3 n	     = normalize( vec3( inQuadUV.x, -inQuadUV.y, z ) );
	float diff   = max( dot( n, normalize( vec3( -0.45, -0.65, 0.60 ) ) ), 0.0 );
	outFragColor = vec4( inColorAlpha.rgb * ( 0.28 + 0.72 * diff ) + vec3( pow( 1.0 - z, 2.5 ) * 0.35 ), 1.0 );
}
