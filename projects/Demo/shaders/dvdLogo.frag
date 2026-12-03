#version 450
#include "bindlessTypes.h"
#include "random.glsl"

layout( location = 0 ) in vec2 inUV;
layout( location = 1 ) flat in uint inTexIndex;
layout( location = 2 ) flat in uint inSeed;
layout( location = 0 ) out vec4 outFragColor;

void main() {
	seed	     = inSeed;
	vec3 tint    = 0.65 + 0.35 * cos( tau * ( rFloat() + vec3( 0.0, 0.33, 0.67 ) ) );
	vec4 tex     = sampleBindless( inTexIndex, SAMPLER_NEAREST_CLAMP, inUV );
	outFragColor = vec4( tex.rgb * tint, tex.a );
}
