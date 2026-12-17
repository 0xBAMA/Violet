#version 450
layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0; // resX | (resY << 16)
	uint param1; // floatBits(scrollIdx)
}
pc;
layout( location = 0 ) out vec4 outColor;
layout( location = 1 ) out uvec2 outPickId;

void main() {
	vec2 res = vec2( float( pc.param0 & 0xFFFFu ), float( pc.param0 >> 16u ) );
	vec2 uv	 = ( gl_FragCoord.xy / res ) * 2.0 - 1.0;
	uv.x *= res.x / max( 1.0, res.y );

	float sel = uintBitsToFloat( pc.param1 );
	float t	  = float( pc.frame ) * 0.016;
	vec2 hub  = vec2( -0.52, 0.0 );
	vec2 d	  = uv - hub;
	float r	  = length( d );
	float ang = atan( d.y, d.x );

	// Calm slate-violet backdrop
	vec3 col = vec3( 0.0f );

	// Central glowing orb -> todo: replace with lens preview
	col += vec3( 0.36, 0.42, 0.68 ) * ( exp( -r * r * 18.0 ) + 0.35 * smoothstep( 0.24, 0.21, r ) * 0.75 );

	col += vec3( 0.24, 0.28, 0.42 ) * smoothstep( 0.008, 0.0, abs( r - 0.46 ) ) * smoothstep( 0.85, 0.35, abs( ang ) );
	uint pickId = 0u;
	for ( int i = 0; i < 3; ++i ) {
		float rel   = float( i ) - sel;
		float a	    = -rel * 0.38;
		float focus = exp( -rel * rel * 3.0 );
		vec2 pod    = hub + vec2( cos( a ), sin( a ) ) * 0.46;
		vec3 accent = ( i == 0 ) ? vec3( 0.85, 0.25, 0.35 ) : ( i == 1 ) ? vec3( 0.22, 0.78, 0.48 ) : vec3( 0.26, 0.55, 0.95 );

		float podMask = smoothstep( mix( 0.042, 0.056, focus ), mix( 0.032, 0.046, focus ), length( uv - pod ) );
		vec2 bRel     = uv - ( pod + vec2( 0.08, 0.0 ) );
		float blade   = step( 0.0, bRel.x ) * step( bRel.x, mix( 0.55, 0.68, focus ) ) * smoothstep( 0.036, 0.030, abs( bRel.y ) );

		if ( podMask > 0.05 || blade > 0.05 ) pickId = uint( i + 1 );
		col = mix( col, mix( vec3( 0.14, 0.16, 0.24 ), accent, 0.18 + 0.35 * focus ), blade * 0.85 );
		col = mix( col, mix( vec3( 0.35, 0.40, 0.55 ), accent, 0.35 + 0.65 * focus ), podMask );
	}
	outColor  = vec4( col, 1.0 );
	outPickId = uvec2( pickId, 0u );
}
