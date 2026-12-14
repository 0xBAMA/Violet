#version 450
#include "bindlessTypes.h"

layout( location = 0 ) in vec2 inUV;
layout( location = 1 ) flat in uint inTexId;
layout( location = 0 ) out vec4 outFragColor;

void main() {
	vec4 tex     = sampleBindless( inTexId, SAMPLER_NEAREST_CLAMP, inUV );
	outFragColor = vec4( tex.rgb, 1.0 );
}
