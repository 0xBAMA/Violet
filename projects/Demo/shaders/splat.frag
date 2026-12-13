#version 450
layout( location = 0 ) in vec2 splatCoord;
layout( location = 1 ) in vec3 splatColor;
layout( location = 2 ) in float splatOpacity;
layout( location = 3 ) in float splatDepth;
layout( location = 4 ) flat in uint splatMode;
layout( location = 0 ) out vec4 outFragColor;
layout( location = 1 ) out uvec2 outPickId;

void main() {
	float r2 = dot( splatCoord, splatCoord );
	if ( splatMode == 1u || splatMode == 2u ) {
		if ( r2 > 1.0 ) discard;
		outFragColor = vec4( splatColor, 1.0 );
		outPickId    = uvec2( 0u, 0u );
		return;
	}
	float power = -4.5 * r2;
	if ( power < -9.0 ) discard;
	float alpha = min( 0.99, splatOpacity * exp( power ) );
	if ( alpha < 0.002 ) discard;
	outFragColor = vec4( splatColor, alpha );
	outPickId    = uvec2( 0u, 0u );
}
