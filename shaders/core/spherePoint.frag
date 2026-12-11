#version 450
layout( location = 0 ) in vec2 inQuadUV;
layout( location = 1 ) in vec4 inColorAlpha;
layout( location = 2 ) in float inDepthRadius;
layout( location = 3 ) flat in uint inPickId;
layout( location = 4 ) in float inDepthFactor;
layout( location = 5 ) flat in uint inTexId;
layout( location = 0 ) out vec4 outFragColor;
layout( location = 1 ) out uvec2 outPickId;

vec4 sampleFolderSprite( vec2 uv ) {
	ivec2 p = ivec2( floor( clamp( uv, 0.0, 0.9999 ) * 16.0 ) );
	int x = p.x, y = p.y;
	// Drop shadow
	if ( ( y == 13 && x >= 3 && x <= 13 ) || ( x == 14 && y >= 4 && y <= 12 ) ) return vec4( 0.05, 0.04, 0.08, 0.95 );
	// Top folder tab (rows 1..3)
	if ( y == 1 && x >= 2 && x <= 6 ) return vec4( 0.60, 0.61, 0.14, 1.0 );
	if ( y == 2 && ( x == 1 || x == 7 ) ) return vec4( 0.60, 0.61, 0.14, 1.0 );
	if ( y == 2 && x >= 2 && x <= 6 ) return vec4( 0.85, 0.87, 0.29, 1.0 );
	if ( y == 3 && ( x == 1 || ( x >= 8 && x <= 13 ) ) ) return vec4( 0.60, 0.61, 0.14, 1.0 );
	if ( y == 3 && x >= 2 && x <= 7 ) return vec4( 0.85, 0.87, 0.29, 1.0 );
	// Main folder body (rows 4..12)
	if ( y >= 4 && y <= 11 && ( x == 1 || x == 13 ) ) return vec4( 0.60, 0.61, 0.14, 1.0 );
	if ( y == 12 && x >= 2 && x <= 12 ) return vec4( 0.60, 0.61, 0.14, 1.0 );
	if ( ( y == 4 || y == 11 ) && x >= 2 && x <= 12 ) return vec4( 1.00, 0.97, 0.80, 1.0 );
	if ( y >= 5 && y <= 10 && x >= 2 && x <= 12 ) {
		bool check = ( ( x + y ) & 1 ) == 0;
		return check ? vec4( 1.00, 0.97, 0.80, 1.0 ) : vec4( 0.99, 0.85, 0.64, 1.0 );
	}
	return vec4( 0.0 );
}

void main() {
	if ( inTexId != 0xFFFFFFFFu ) {
		vec4 tex = sampleFolderSprite( inQuadUV * 0.5 + 0.5 );
		if ( tex.a <= 0.1 ) discard;
		gl_FragDepth = clamp( gl_FragCoord.z + max( 0.008, inDepthRadius * 1.35 ), 0.001, 0.999 );
		outFragColor = vec4( tex.rgb * inColorAlpha.rgb * inDepthFactor, tex.a * inColorAlpha.a );
		outPickId    = uvec2( inPickId, 0u );
		return;
	}
	float r2 = dot( inQuadUV, inQuadUV );
	if ( r2 > 1.0 || inColorAlpha.a <= 0.001 ) discard;
	if ( inColorAlpha.a < 0.999 ) {
		const float bayer4[ 16 ] =
		    float[ 16 ]( 0.0 / 16.0, 8.0 / 16.0, 2.0 / 16.0, 10.0 / 16.0, 12.0 / 16.0, 4.0 / 16.0, 14.0 / 16.0, 6.0 / 16.0, 3.0 / 16.0,
				 11.0 / 16.0, 1.0 / 16.0, 9.0 / 16.0, 15.0 / 16.0, 7.0 / 16.0, 13.0 / 16.0, 5.0 / 16.0 );
		ivec2 bp = ivec2( gl_FragCoord.xy ) & 3;
		if ( inColorAlpha.a <= bayer4[ bp.y * 4 + bp.x ] ) discard;
	}
	float z	     = sqrt( 1.0 - r2 );
	gl_FragDepth = clamp( gl_FragCoord.z + z * inDepthRadius, 0.001, 0.999 );
	vec3 n	     = normalize( vec3( inQuadUV.x, -inQuadUV.y, z ) );
	float diff   = max( dot( n, normalize( vec3( -0.45, -0.65, 0.60 ) ) ), 0.0 );
	vec3 base    = inColorAlpha.rgb * inDepthFactor;
	outFragColor = vec4( base * ( 0.28 + 0.72 * diff ) + vec3( pow( 1.0 - z, 2.5 ) * 0.30 * inDepthFactor ), inColorAlpha.a );
	outPickId    = uvec2( inPickId, 0u );
}
