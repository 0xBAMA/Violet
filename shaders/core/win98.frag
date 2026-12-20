#version 460
#extension GL_EXT_samplerless_texture_functions : require
#include "bindlessTypes.h"
layout( set = 0, binding = 0 ) uniform utexture2D globalUTextures[];
const uint WIN98_STYLE_SUBPICK_TEX = 0xFEu;
const uint WIN98_GRAD_TEXTURED     = 3u;

layout( location = 0 ) in vec2 inLocalUV;
layout( location = 1 ) in vec4 inColor;
layout( location = 2 ) flat in uvec4 inMeta;
layout( location = 3 ) flat in vec2 inSizePx;

layout( location = 0 ) out vec4 outFragColor;
layout( location = 1 ) out uint outPickId;

// Style IDs: 0=flat, 1=raisedOut, 2=sunkenIn, 3=windowFrame, 4=titleGrad, 5=radioCircle, 6=navSprite, 7=checkMark, 8=downArrow
float evalSprite( uint spr, vec2 uv ) {
	ivec2 p = ivec2( floor( clamp( uv, 0.0, 0.999 ) * 12.0 ) );
	int x = p.x, y = p.y;
	if ( spr == 1u ) { // Back arrow
		int dy = abs( y - 5 );
		return ( ( x >= 2 && x <= 6 && dy <= ( x - 2 ) ) || ( x >= 6 && x <= 9 && dy <= 1 ) ) ? 1.0 : 0.0;
	} else if ( spr == 2u ) { // Forward arrow
		int dy = abs( y - 5 );
		return ( ( x >= 5 && x <= 9 && dy <= ( 9 - x ) ) || ( x >= 2 && x <= 5 && dy <= 1 ) ) ? 1.0 : 0.0;
	} else if ( spr == 3u ) { // Up folder arrow
		int dx = abs( x - 5 );
		return ( ( y >= 2 && y <= 6 && dx <= ( y - 2 ) ) || ( y >= 6 && y <= 9 && dx <= 1 ) ) ? 1.0 : 0.0;
	} else if ( spr == 4u ) { // Home house
		int dx = abs( x - 5 );
		return ( ( y >= 1 && y <= 5 && dx <= ( y - 1 ) ) || ( y >= 6 && y <= 10 && x >= 3 && x <= 8 && !( y >= 8 && x >= 5 && x <= 6 ) ) ) ? 1.0 : 0.0;
	} else if ( spr == 5u ) { // Checkmark
		return ( ( x == 2 && y >= 5 && y <= 7 ) || ( x == 3 && y >= 6 && y <= 8 ) || ( x == 4 && y >= 7 && y <= 9 ) || ( x == 5 && y >= 6 && y <= 8 ) || ( x == 6 && y >= 5 && y <= 7 ) || ( x == 7 && y >= 4 && y <= 6 ) || ( x == 8 && y >= 3 && y <= 5 ) || ( x == 9 && y >= 2 && y <= 4 ) ) ? 1.0 : 0.0;
	} else if ( spr == 6u ) { // Dropdown down-triangle
		int dx = abs( x - 5 );
		return ( y >= 4 && y <= 8 && dx <= ( 8 - y ) ) ? 1.0 : 0.0;
	} else if ( spr == 7u ) { // Close X
		return ( x >= 2 && x <= 9 && y >= 2 && y <= 9 && ( abs( x - y ) <= 1 || abs( ( 11 - x ) - y ) <= 1 ) ) ? 1.0 : 0.0;
	}
	return 0.0;
}

void main() {
	// if ( inMeta.z == WIN98_GRAD_TEXTURED && inMeta.w != 0xFFFFFFFFu ) {
		// vec4 tex = sampleBindless( inMeta.w, SAMPLER_LINEAR_CLAMP, inLocalUV );
		// outFragColor = vec4( tex.rgb * inColor.rgb, tex.a * inColor.a );
		// outPickId = inMeta.y;
		// return;
	// }
	if ( ( inMeta.z & 0xFFFFu ) == WIN98_GRAD_TEXTURED && inMeta.w != 0xFFFFFFFFu ) {
		float v0 = float( ( inMeta.z >> 16u ) & 0xFFFFu ) / 65535.0;
		float v1 = ( ( inMeta.x & 0xFFu ) == WIN98_STYLE_SUBPICK_TEX ) ? 1.0 : ( float( ( inMeta.x >> 16u ) & 0xFFFFu ) / 65535.0 );
		vec2 uv = vec2( inLocalUV.x, mix( v0, ( v1 > v0 ) ? v1 : 1.0, inLocalUV.y ) );
		vec4 tex = sampleBindless( inMeta.w, SAMPLER_LINEAR_CLAMP, uv );
		outFragColor = vec4( tex.rgb * inColor.rgb, tex.a * inColor.a );
		outPickId = inMeta.y;
		if ( ( inMeta.x & 0xFFu ) == WIN98_STYLE_SUBPICK_TEX ) {
			uint subTexId = ( inMeta.x >> 8u ) & 0xFFFFu;
			ivec2 sz = textureSize( globalUTextures[ nonuniformEXT( subTexId ) ], 0 );
			ivec2 tc = clamp( ivec2( uv * vec2( sz ) ), ivec2( 0 ), max( ivec2( 0 ), sz - ivec2( 1 ) ) );
			uint subId = texelFetch( globalUTextures[ nonuniformEXT( subTexId ) ], tc, 0 ).r;
			if ( subId != 0u ) outPickId = inMeta.y + subId;
		}
		return;
	}

	vec2 px = inLocalUV * inSizePx;
	vec3 col = inColor.rgb;
	float alpha = inColor.a;
	uint style = inMeta.x & 0xFFu;
	uint sprId = ( inMeta.x >> 8u ) & 0xFFu;

	const vec3 hiOuter = vec3( 1.00, 1.00, 1.00 );
	const vec3 hiInner = vec3( 0.87, 0.87, 0.87 );
	const vec3 shInner = vec3( 0.50, 0.50, 0.50 );
	const vec3 shOuter = vec3( 0.04, 0.04, 0.04 );

	if ( style == 1u || style == 3u ) { // Raised 2px Win98 bevel
		bool top1 = px.y < 1.0, left1 = px.x < 1.0;
		bool bot1 = px.y >= inSizePx.y - 1.0, right1 = px.x >= inSizePx.x - 1.0;
		bool top2 = px.y < 2.0, left2 = px.x < 2.0;
		bool bot2 = px.y >= inSizePx.y - 2.0, right2 = px.x >= inSizePx.x - 2.0;
		if ( bot1 || right1 )
			col = shOuter;
		else if ( top1 || left1 )
			col = ( style == 3u ) ? hiInner : hiOuter;
		else if ( bot2 || right2 )
			col = shInner;
		else if ( top2 || left2 )
			col = ( style == 3u ) ? hiOuter : hiInner;
	} else if ( style == 2u ) { // Sunken 2px Win98 bevel
		bool top1 = px.y < 1.0, left1 = px.x < 1.0;
		bool bot1 = px.y >= inSizePx.y - 1.0, right1 = px.x >= inSizePx.x - 1.0;
		bool top2 = px.y < 2.0, left2 = px.x < 2.0;
		bool bot2 = px.y >= inSizePx.y - 2.0, right2 = px.x >= inSizePx.x - 2.0;
		if ( top1 || left1 )
			col = shInner;
		else if ( bot1 || right1 )
			col = hiOuter;
		else if ( top2 || left2 )
			col = shOuter;
		else if ( bot2 || right2 )
			col = hiInner;
	} else if ( style == 4u ) { // Classic Win98 navy-to-sky active title gradient
		col = mix( vec3( 0.00, 0.00, 0.50 ), vec3( 0.06, 0.52, 0.82 ), clamp( inLocalUV.x, 0.0, 1.0 ) );
	} else if ( style == 5u ) { // Radio button circle
		vec2 d = ( inLocalUV - 0.5 ) * 2.0;
		float r2 = dot( d, d );
		if ( r2 > 1.0 ) discard;
		col = ( r2 > 0.72 ) ? ( ( d.x + d.y < 0.0 ) ? shInner : hiOuter ) : ( r2 > 0.52 ) ? ( ( d.x + d.y < 0.0 ) ? shOuter : hiInner ) : ( ( sprId > 0u && r2 < 0.22 ) ? vec3( 0.04 ) : vec3( 1.0 ) );
	} else if ( style == 6u ) { // Crisp pixel-art icon sprite
		if ( evalSprite( sprId, inLocalUV ) < 0.5 ) discard;
	} else if ( style == 7u ) { // Diagonal stripes visualizing continuous gradient sweep
		float g = clamp( inLocalUV.x, 0.0, 1.0 );
		float stripe = mod( floor( px.x + px.y ), 6.0 );
		vec3 gradCol = mix( col * 0.30, mix( col, vec3( 1.0 ), 0.78 ), g );
		col = ( stripe < 3.0 ) ? gradCol : mix( col * 0.22, col * 0.55, g );
	}

	uint gradMode = inMeta.z;
	uint pickSpan = max( 1u, inMeta.w );
	uint pickOut = inMeta.y;
	if ( inMeta.y != 0u && pickSpan > 1u ) {
		if ( gradMode == 1u ) {
			float u = clamp( inLocalUV.x, 0.0, 0.999999 );
			pickOut = inMeta.y + uint( u * float( pickSpan ) );
		} else if ( gradMode == 2u ) {
			vec2 d = inLocalUV - 0.5;
			float ang = fract( atan( d.y, d.x ) / 6.2831853 + 0.25 );
			pickOut = inMeta.y + uint( clamp( ang, 0.0, 0.999999 ) * float( pickSpan ) );
		}
	}

	outFragColor = vec4( col, alpha );
	outPickId = pickOut;
}
