#version 450

layout( set = 1, binding = 0 ) uniform CameraUBO {
	mat4 viewProj;
	mat4 lightViewProj;
	vec4 sunDirAndTime;
}
cam;

layout( set = 1, binding = 2 ) uniform sampler2D shadowMap;

layout( location = 0 ) in vec3 inNormal;
layout( location = 1 ) in vec3 inColor;
layout( location = 2 ) in vec3 inWorldPos;
layout( location = 3 ) in float inFlag;

layout( location = 0 ) out vec4 outFragColor;

const vec2 poissonDisk[ 12 ] = vec2[ 12 ]( vec2( -0.326, -0.406 ), vec2( -0.840, -0.074 ), vec2( -0.696, 0.457 ), vec2( -0.203, 0.621 ),
					   vec2( 0.962, -0.195 ), vec2( 0.473, -0.480 ), vec2( 0.519, 0.767 ), vec2( 0.185, -0.893 ),
					   vec2( 0.000, 0.000 ), vec2( -0.420, 0.120 ), vec2( 0.380, 0.240 ), vec2( -0.110, -0.550 ) );

float ignNoise( vec2 p ) {
	return fract( 52.9829189 * fract( dot( p, vec2( 0.06711056, 0.00583715 ) ) ) );
}

float computeShadow( vec3 worldPos, float ndotl, float ign ) {
	vec4 lClip	= cam.lightViewProj * vec4( worldPos, 1.0 );
	vec2 uv		= ( lClip.xy / lClip.w ) * 0.5 + 0.5;
	float zReceiver = 1.0 - ( lClip.z / lClip.w );
	if ( uv.x < 0.002 || uv.x > 0.998 || uv.y < 0.002 || uv.y > 0.998 || zReceiver <= 0.001 || zReceiver >= 0.999 ) return 1.0;

	float bias  = max( 0.0012 * ( 1.0 - ndotl ), 0.00045 );
	float angle = 6.283185 * ign;
	mat2 rot    = mat2( cos( angle ), -sin( angle ), sin( angle ), cos( angle ) );

	float lit = 0.0;
	for ( int i = 0; i < 12; ++i ) {
		float d = texture( shadowMap, clamp( uv + ( rot * poissonDisk[ i ] ) * 0.0017, 0.001, 0.999 ) ).r;
		lit += ( zReceiver + bias >= d ) ? 1.0 : 0.0;
	}
	float sh = lit / 12.0;
	return ( sh > 0.04 && sh < 0.96 ) ? mix( sh, step( ign, sh ), 0.55 ) : sh;
}

void main() {
	float ign = ignNoise( floor( gl_FragCoord.xy ) );

	if ( inFlag < -0.5 ) {
		if ( ign > 0.34 ) discard;
		outFragColor = vec4( inColor * 1.15, 1.0 );
		return;
	}

	vec3 n	       = normalize( inNormal );
	float backLeaf = ( inFlag > 0.5 && gl_FrontFacing ) ? 0.52 : 1.0;
	vec3 surfRgb   = inColor;

	bool isTreeOrRock   = ( inFlag > 0.5 );
	bool isTerrainGrass = ( !isTreeOrRock && abs( n.y ) > 0.45 && surfRgb.g > surfRgb.r * 1.08 && surfRgb.g > surfRgb.b * 1.08 );
	bool isWater	    = ( !isTreeOrRock && abs( n.y ) > 0.85 && surfRgb.b > surfRgb.g * 1.10 );

	bool isSteepCliff = ( !isTreeOrRock && !isWater && abs( n.y ) < 0.78 );

	if ( isTerrainGrass && !isSteepCliff ) {
		vec2 warp =
		    vec2( sin( inWorldPos.z * 31.0 + sin( inWorldPos.x * 19.0 ) ), cos( inWorldPos.x * 29.0 + cos( inWorldPos.z * 23.0 ) ) ) * 0.018;
		vec2 p	       = ( inWorldPos.xz + warp ) * 240.0;
		vec2 cell      = floor( p );
		vec2 f	       = fract( p ) - 0.5;
		float h	       = fract( sin( dot( cell, vec2( 127.1, 311.7 ) ) ) * 43758.5453 );
		float ang      = h * 6.28318;
		vec2 dir       = vec2( cos( ang ), sin( ang ) );
		float blade    = smoothstep( 0.36, 0.05, abs( dot( f, vec2( -dir.y, dir.x ) ) ) ) * step( abs( dot( f, dir ) ), 0.46 );
		float patchVar = 0.95 + 0.07 * sin( ( inWorldPos.x + warp.x ) * 17.0 ) * cos( ( inWorldPos.z + warp.y ) * 15.0 );
		vec3 sageMix   = mix( surfRgb, vec3( surfRgb.g * 0.80, surfRgb.g * 1.02, surfRgb.g * 0.50 ), 0.24 );
		surfRgb	       = sageMix * patchVar * mix( 0.94, 1.08, blade * ( 0.45 + 0.55 * h ) );
	} else if ( isSteepCliff ) {
		// Organic value-noise soil & rock grain (no periodic sine waves)
		float cliffAmt = smoothstep( 0.78, 0.35, abs( n.y ) );
		vec3 p3	       = inWorldPos * vec3( 85.0, 175.0, 85.0 );
		vec3 ip	       = floor( p3 );
		vec3 fp	       = fract( p3 );
		fp	       = fp * fp * ( 3.0 - 2.0 * fp );
		float n000     = fract( sin( dot( ip + vec3( 0, 0, 0 ), vec3( 127.1, 311.7, 74.7 ) ) ) * 43758.5453 );
		float n100     = fract( sin( dot( ip + vec3( 1, 0, 0 ), vec3( 127.1, 311.7, 74.7 ) ) ) * 43758.5453 );
		float n010     = fract( sin( dot( ip + vec3( 0, 1, 0 ), vec3( 127.1, 311.7, 74.7 ) ) ) * 43758.5453 );
		float n110     = fract( sin( dot( ip + vec3( 1, 1, 0 ), vec3( 127.1, 311.7, 74.7 ) ) ) * 43758.5453 );
		float n001     = fract( sin( dot( ip + vec3( 0, 0, 1 ), vec3( 127.1, 311.7, 74.7 ) ) ) * 43758.5453 );
		float n101     = fract( sin( dot( ip + vec3( 1, 0, 1 ), vec3( 127.1, 311.7, 74.7 ) ) ) * 43758.5453 );
		float n011     = fract( sin( dot( ip + vec3( 0, 1, 1 ), vec3( 127.1, 311.7, 74.7 ) ) ) * 43758.5453 );
		float n111     = fract( sin( dot( ip + vec3( 1, 1, 1 ), vec3( 127.1, 311.7, 74.7 ) ) ) * 43758.5453 );
		float n00      = mix( n000, n100, fp.x );
		float n10      = mix( n010, n110, fp.x );
		float n01      = mix( n001, n101, fp.x );
		float n11      = mix( n011, n111, fp.x );
		float n0       = mix( n00, n10, fp.y );
		float n1       = mix( n01, n11, fp.y );
		float fbm      = mix( n0, n1, fp.z );
		vec2 gCell     = floor( vec2( ( inWorldPos.x - inWorldPos.z ) * 260.0, inWorldPos.y * 340.0 ) );
		float grit     = fract( sin( dot( gCell, vec2( 91.7, 269.5 ) ) ) * 43758.5453 );
		vec3 earthCol  = mix( vec3( 0.34, 0.24, 0.15 ), vec3( 0.44, 0.33, 0.21 ), fbm );
		surfRgb	       = mix( surfRgb, earthCol * ( 0.80 + 0.28 * fbm + 0.12 * grit ), cliffAmt );
		vec3 pert      = vec3( ( fbm - 0.5 ) * 0.34, ( grit - 0.5 ) * 0.24, ( n1 - n0 ) * 0.34 );
		n	       = normalize( n + pert * cliffAmt );
	} else if ( isWater ) {
		float ripple =
		    0.97 + 0.04 * sin( inWorldPos.x * 95.0 + cam.sunDirAndTime.w * 2.2 ) * cos( inWorldPos.z * 90.0 - cam.sunDirAndTime.w * 1.8 );
		surfRgb = mix( surfRgb, vec3( 0.30, 0.50, 0.68 ), 0.65 ) * ripple;
	}

	vec3 lDir	= normalize( cam.sunDirAndTime.xyz );
	float ndotl	= max( dot( n, lDir ), 0.0 );
	bool isSideWall = ( !isTreeOrRock && abs( n.y ) < 0.05 && ( abs( inWorldPos.x ) > 0.495 || abs( inWorldPos.z ) > 0.495 ) );

	float rawVis = isSideWall ? 0.35 : ( ( ndotl > 0.0 ) ? computeShadow( inWorldPos, isTreeOrRock ? max( ndotl, 0.35 ) : ndotl, ign ) : 0.0 );
	float vis    = isTreeOrRock ? mix( 0.16, 1.0, rawVis ) : mix( 0.24, 1.0, rawVis );
	float shade  = clamp(
	     vis * ( isTreeOrRock ? ( ( 0.16 + 0.84 * ndotl ) * backLeaf ) : ( isSideWall ? ( 0.42 + 0.58 * ndotl ) : ( 0.26 + 0.74 * ndotl ) ) ), 0.0,
	     1.0 );

	vec3 treeDusty	= mix( surfRgb, vec3( dot( surfRgb, vec3( 0.42, 0.48, 0.10 ) ) ) * vec3( 0.95, 1.02, 0.68 ), 0.28 );
	vec3 linAlbedo	= isTreeOrRock ? pow( max( treeDusty, vec3( 0.0 ) ), vec3( 1.12 ) ) : ( surfRgb * surfRgb );
	vec3 skyAmbient = isTreeOrRock ? mix( vec3( 0.14, 0.19, 0.26 ), vec3( 0.38, 0.46, 0.56 ), 0.5 + 0.5 * n.y ) * mix( 0.62, 1.0, backLeaf )
				       : mix( vec3( 0.22, 0.27, 0.33 ), vec3( 0.38, 0.46, 0.56 ), 0.5 + 0.5 * n.y );
	float dayMix	= clamp( cam.sunDirAndTime.w, 0.0, 1.0 );
	vec3 keyColor	= mix( vec3( 0.72, 0.86, 1.15 ), vec3( 1.55, 1.44, 1.22 ), dayMix );
	vec3 sunLight	= keyColor * shade;
	vec3 skyTint	= skyAmbient * mix( vec3( 0.78, 0.88, 1.12 ), vec3( 1.0, 1.0, 1.0 ), dayMix );
	vec3 linLit	= linAlbedo * ( skyTint + sunLight );
	outFragColor	= vec4( clamp( linLit, 0.0, 4.0 ), 1.0 );
}
