// =============================================================================
// bindlessTypes.h - Shared CPU (C++) & GPU (GLSL) Bindless Constants & Enums
// =============================================================================
#ifndef BINDLESSTYPES_H
#define BINDLESSTYPES_H

#ifdef __cplusplus
#include <cstdint>
namespace bindless {
using uint = uint32_t;
#else
#extension GL_EXT_nonuniform_qualifier : require
#endif

const uint BINDLESS_SET = 0u;
const uint BINDING_SAMPLED_IMAGES = 0u;
const uint BINDING_SAMPLERS = 1u;
const uint BINDING_STORAGE_IMAGES = 2u;
const uint BINDING_SAMPLED_UIMAGES = 3u;

const uint MAX_BINDLESS_TEXTURES = 4096u;
const uint MAX_BINDLESS_SAMPLERS = 16u;
const uint MAX_BINDLESS_STORAGE = 1024u;
const uint INVALID_HANDLE = 0xFFFFFFFFu;

const uint SAMPLER_NEAREST_CLAMP = 0u;
const uint SAMPLER_NEAREST_REPEAT = 1u;
const uint SAMPLER_LINEAR_CLAMP = 2u;
const uint SAMPLER_LINEAR_REPEAT = 3u;
const uint SAMPLER_LINEAR_BORDER_0 = 4u;
const uint SAMPLER_LINEAR_BORDER_1 = 5u;
const uint DEFAULT_SAMPLER_COUNT = 6u;

#ifdef __cplusplus
enum class samplerType_e : uint32_t { NEAREST_CLAMP = SAMPLER_NEAREST_CLAMP, NEAREST_REPEAT = SAMPLER_NEAREST_REPEAT, LINEAR_CLAMP = SAMPLER_LINEAR_CLAMP, LINEAR_REPEAT = SAMPLER_LINEAR_REPEAT, LINEAR_BORDER_0 = SAMPLER_LINEAR_BORDER_0, LINEAR_BORDER_1 = SAMPLER_LINEAR_BORDER_1 };
} // namespace bindless
#else
layout( set = 0, binding = 0 ) uniform texture2D globalTextures[];
layout( set = 0, binding = 1 ) uniform sampler globalSamplers[];
layout( set = 0, binding = 2, rgba8 ) uniform image2D globalStorageImages[];
layout( set = 0, binding = 3 ) uniform utexture2D globalUTextures[];

vec4 sampleBindless( uint texId, uint samplerId, vec2 uv ) {
	return texture( sampler2D( globalTextures[ nonuniformEXT( texId ) ], globalSamplers[ nonuniformEXT( samplerId ) ] ), uv );
}

uvec4 fetchBindlessUint( uint texId, ivec2 coord, int lod ) {
	return texelFetch( globalUTextures[ nonuniformEXT( texId ) ], coord, lod );
}
#endif

#endif
