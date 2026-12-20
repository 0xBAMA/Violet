#version 450

layout( push_constant ) uniform PushConstants {
	uint wangSeed;
	uint frame;
	uint param0; // hoveredIdx (0..27, or 0xFFFF if none)
	uint param1; // resX | (resY << 16)
}
pc;

layout( set = 1, binding = 0 ) uniform GlassLegendMarker {
	vec4 markerVdNd; // x = Vd, y = nd, z = active (1.0 or 0.0), w = unused
};
layout( location = 0 ) out vec4 outColor;
layout( location = 1 ) out uint outPickId;

// Watertight polygon mesh in (Vd, nd) coordinates tiling [90..15] x [2.00..1.45] with zero gaps
const vec2 POLY_VERTS[ 127 ] = vec2[ 127 ](
    // 0: A (4 verts)
    vec2( 90.0, 1.49 ), vec2( 68.0, 1.49 ), vec2( 62.0, 1.54 ), vec2( 90.0, 1.54 ),
    // 1: B (3 verts)
    vec2( 68.0, 1.49 ), vec2( 62.0, 1.49 ), vec2( 62.0, 1.54 ),
    // 2: C (4 verts)
    vec2( 62.0, 1.49 ), vec2( 58.0, 1.495 ), vec2( 58.0, 1.54 ), vec2( 62.0, 1.54 ),
    // 3: D (4 verts)
    vec2( 58.0, 1.495 ), vec2( 55.0, 1.50 ), vec2( 55.0, 1.54 ), vec2( 58.0, 1.54 ),
    // 4: E (4 verts)
    vec2( 55.0, 1.50 ), vec2( 50.0, 1.515 ), vec2( 50.0, 1.55 ), vec2( 55.0, 1.54 ),
    // 5: F (4 verts)
    vec2( 50.0, 1.515 ), vec2( 45.0, 1.532 ), vec2( 45.0, 1.565 ), vec2( 50.0, 1.55 ),
    // 6: G (4 verts)
    vec2( 45.0, 1.532 ), vec2( 40.0, 1.55 ), vec2( 40.0, 1.585 ), vec2( 45.0, 1.565 ),
    // 7: H (4 verts)
    vec2( 40.0, 1.55 ), vec2( 35.0, 1.605 ), vec2( 35.0, 1.65 ), vec2( 40.0, 1.585 ),
    // 8: I (4 verts)
    vec2( 35.0, 1.605 ), vec2( 30.0, 1.68 ), vec2( 30.0, 1.74 ), vec2( 35.0, 1.65 ),
    // 9: J (6 verts)
    vec2( 30.0, 1.68 ), vec2( 25.0, 1.77 ), vec2( 18.0, 2.00 ), vec2( 20.0, 2.00 ), vec2( 26.0, 1.81 ), vec2( 30.0, 1.74 ),
    // 10: K (4 verts)
    vec2( 62.0, 1.54 ), vec2( 55.0, 1.54 ), vec2( 55.0, 1.56 ), vec2( 60.0, 1.56 ),
    // 11: L (3 verts)
    vec2( 60.0, 1.56 ), vec2( 55.0, 1.56 ), vec2( 55.0, 1.60 ),
    // 12: M (5 verts)
    vec2( 55.0, 1.54 ), vec2( 50.0, 1.55 ), vec2( 50.0, 1.60 ), vec2( 55.0, 1.60 ), vec2( 55.0, 1.56 ),
    // 13: N (4 verts)
    vec2( 50.0, 1.55 ), vec2( 45.0, 1.565 ), vec2( 43.0, 1.575 ), vec2( 43.0, 1.71 ), vec2( 50.0, 1.675 ),
    // 14: O (6 verts)
    vec2( 43.0, 1.575 ), vec2( 40.0, 1.585 ), vec2( 35.0, 1.65 ), vec2( 30.0, 1.74 ), vec2( 35.0, 1.74 ), vec2( 43.0, 1.71 ),
    // 15: P (4 verts)
    vec2( 90.0, 1.54 ), vec2( 62.0, 1.54 ), vec2( 62.0, 1.63 ), vec2( 90.0, 1.63 ),
    // 16: Q (5 verts)
    vec2( 62.0, 1.54 ), vec2( 60.0, 1.56 ), vec2( 55.0, 1.60 ), vec2( 55.0, 1.655 ), vec2( 62.0, 1.63 ),
    // 17: R (4 verts)
    vec2( 55.0, 1.60 ), vec2( 50.0, 1.60 ), vec2( 50.0, 1.675 ), vec2( 55.0, 1.655 ),
    // 18: S (6 verts)
    vec2( 90.0, 1.63 ), vec2( 62.0, 1.63 ), vec2( 55.0, 1.655 ), vec2( 50.0, 1.675 ), vec2( 50.0, 1.75 ), vec2( 90.0, 1.75 ),
    // 19: T (7 verts - closes cleanly along (50.0, 1.675) -> (50.0, 1.75) -> (39.0, 1.81))
    vec2( 50.0, 1.675 ), vec2( 43.0, 1.71 ), vec2( 35.0, 1.74 ), vec2( 30.0, 1.74 ), vec2( 26.0, 1.81 ), vec2( 39.0, 1.81 ), vec2( 50.0, 1.75 ),
    // 20: U (5 verts)
    vec2( 50.0, 1.75 ), vec2( 39.0, 1.81 ), vec2( 26.0, 1.81 ), vec2( 20.0, 2.00 ), vec2( 50.0, 2.00 ),
    // 21: V (4 verts)
    vec2( 90.0, 1.75 ), vec2( 50.0, 1.75 ), vec2( 50.0, 2.00 ), vec2( 90.0, 2.00 ),
    // 22: W (4 verts)
    vec2( 90.0, 1.45 ), vec2( 62.0, 1.45 ), vec2( 62.0, 1.49 ), vec2( 90.0, 1.49 ),
    // 23: X (4 verts)
    vec2( 62.0, 1.45 ), vec2( 55.0, 1.45 ), vec2( 55.0, 1.50 ), vec2( 62.0, 1.49 ),
    // 24: Y (4 verts)
    vec2( 55.0, 1.45 ), vec2( 50.0, 1.45 ), vec2( 50.0, 1.515 ), vec2( 55.0, 1.50 ),
    // 25: Z (4 verts)
    vec2( 50.0, 1.45 ), vec2( 40.0, 1.45 ), vec2( 40.0, 1.55 ), vec2( 50.0, 1.515 ),
    // 26: AA (6 verts)
    vec2( 40.0, 1.45 ), vec2( 15.0, 1.45 ), vec2( 15.0, 1.65 ), vec2( 32.0, 1.65 ), vec2( 35.0, 1.605 ), vec2( 40.0, 1.55 ),
    // 27: BB (6 verts)
    vec2( 32.0, 1.65 ), vec2( 15.0, 1.65 ), vec2( 15.0, 2.00 ), vec2( 18.0, 2.00 ), vec2( 25.0, 1.77 ), vec2( 30.0, 1.68 ) );

const ivec2 POLY_RANGES[ 28 ] = ivec2[ 28 ]( ivec2( 0, 4 ), ivec2( 4, 3 ), ivec2( 7, 4 ), ivec2( 11, 4 ), ivec2( 15, 4 ), ivec2( 19, 4 ), ivec2( 23, 4 ), ivec2( 27, 4 ), ivec2( 31, 4 ), ivec2( 35, 6 ), ivec2( 41, 4 ), ivec2( 45, 3 ), ivec2( 48, 5 ), ivec2( 53, 5 ), ivec2( 58, 6 ), ivec2( 64, 4 ), ivec2( 68, 5 ), ivec2( 73, 4 ), ivec2( 77, 6 ), ivec2( 83, 7 ), ivec2( 90, 5 ), ivec2( 95, 4 ), ivec2( 99, 4 ), ivec2( 103, 4 ), ivec2( 107, 4 ), ivec2( 111, 4 ), ivec2( 115, 6 ), ivec2( 121, 6 ) );

const vec3 REGION_COLORS[ 28 ] = vec3[ 28 ]( vec3( 0.90, 0.66, 0.78 ), // A
					     vec3( 0.84, 0.74, 0.92 ), // B
					     vec3( 0.80, 0.86, 0.97 ), // C
					     vec3( 0.72, 0.82, 0.96 ), // D
					     vec3( 0.46, 0.76, 0.74 ), // E
					     vec3( 0.40, 0.74, 0.58 ), // F
					     vec3( 0.42, 0.76, 0.46 ), // G
					     vec3( 0.46, 0.80, 0.34 ), // H
					     vec3( 0.62, 0.92, 0.42 ), // I
					     vec3( 0.98, 0.94, 0.36 ), // J
					     vec3( 0.32, 0.46, 0.78 ), // K
					     vec3( 0.42, 0.52, 0.82 ), // L
					     vec3( 0.34, 0.60, 0.56 ), // M
					     vec3( 0.34, 0.58, 0.50 ), // N
					     vec3( 0.32, 0.56, 0.24 ), // O
					     vec3( 0.89, 0.38, 0.92 ), // P
					     vec3( 0.16, 0.28, 0.68 ), // Q
					     vec3( 0.28, 0.48, 0.76 ), // R
					     vec3( 0.14, 0.22, 0.66 ), // S
					     vec3( 0.24, 0.40, 0.18 ), // T
					     vec3( 0.52, 0.40, 0.20 ), // U
					     vec3( 0.09, 0.12, 0.46 ), // V
					     vec3( 0.91, 0.84, 0.96 ), // W
					     vec3( 0.80, 0.85, 0.96 ), // X
					     vec3( 0.82, 0.96, 0.94 ), // Y
					     vec3( 0.80, 0.95, 0.84 ), // Z
					     vec3( 0.82, 0.96, 0.76 ), // AA
					     vec3( 0.98, 0.97, 0.84 )  // BB
);

const vec4 REGION_LABELS[ 28 ] = vec4[ 28 ]( vec4( 75.0, 1.515, 0.0, -1.0 ),  // A
					     vec4( 64.2, 1.508, 1.0, -1.0 ),  // B
					     vec4( 60.0, 1.516, 2.0, -1.0 ),  // C
					     vec4( 56.5, 1.518, 3.0, -1.0 ),  // D
					     vec4( 52.5, 1.528, 4.0, -1.0 ),  // E
					     vec4( 47.5, 1.545, 5.0, -1.0 ),  // F
					     vec4( 42.5, 1.562, 6.0, -1.0 ),  // G
					     vec4( 37.6, 1.602, 7.0, -1.0 ),  // H
					     vec4( 32.6, 1.675, 8.0, -1.0 ),  // I
					     vec4( 24.5, 1.835, 9.0, -1.0 ),  // J
					     vec4( 57.5, 1.550, 10.0, -1.0 ), // K
					     vec4( 56.8, 1.576, 11.0, -1.0 ), // L
					     vec4( 52.5, 1.575, 12.0, -1.0 ), // M
					     vec4( 46.5, 1.635, 13.0, -1.0 ), // N
					     vec4( 38.2, 1.672, 14.0, -1.0 ), // O
					     vec4( 75.0, 1.585, 15.0, -1.0 ), // P
					     vec4( 58.6, 1.608, 16.0, -1.0 ), // Q
					     vec4( 52.5, 1.635, 17.0, -1.0 ), // R
					     vec4( 70.0, 1.690, 18.0, -1.0 ), // S
					     vec4( 39.5, 1.762, 19.0, -1.0 ), // T
					     vec4( 36.5, 1.900, 20.0, -1.0 ), // U
					     vec4( 70.0, 1.875, 21.0, -1.0 ), // V
					     vec4( 75.0, 1.470, 22.0, -1.0 ), // W
					     vec4( 58.5, 1.472, 23.0, -1.0 ), // X
					     vec4( 52.5, 1.478, 24.0, -1.0 ), // Y
					     vec4( 45.0, 1.490, 25.0, -1.0 ), // Z
					     vec4( 28.0, 1.545, 0.0, 0.0 ),   // AA
					     vec4( 20.5, 1.780, 1.0, 1.0 )    // BB
);

uint getAlphaRowBits( int ch, int row ) {
	const uint FONT_AZ[ 26 * 6 ] = uint[ 26 * 6 ]( 6u, 9u, 9u, 15u, 9u, 9u,	  // A
						       14u, 9u, 14u, 9u, 9u, 14u, // B
						       7u, 8u, 8u, 8u, 8u, 7u,	  // C
						       14u, 9u, 9u, 9u, 9u, 14u,  // D
						       15u, 8u, 14u, 8u, 8u, 15u, // E
						       15u, 8u, 14u, 8u, 8u, 8u,  // F
						       7u, 8u, 11u, 9u, 9u, 7u,	  // G
						       9u, 9u, 15u, 9u, 9u, 9u,	  // H
						       14u, 4u, 4u, 4u, 4u, 14u,  // I
						       7u, 2u, 2u, 2u, 10u, 4u,	  // J
						       9u, 10u, 12u, 10u, 9u, 9u, // K
						       8u, 8u, 8u, 8u, 8u, 15u,	  // L
						       9u, 15u, 15u, 9u, 9u, 9u,  // M
						       9u, 13u, 11u, 9u, 9u, 9u,  // N
						       6u, 9u, 9u, 9u, 9u, 6u,	  // O
						       14u, 9u, 14u, 8u, 8u, 8u,  // P
						       6u, 9u, 9u, 11u, 10u, 5u,  // Q
						       14u, 9u, 14u, 10u, 9u, 9u, // R
						       7u, 8u, 6u, 1u, 1u, 14u,	  // S
						       15u, 4u, 4u, 4u, 4u, 4u,	  // T
						       9u, 9u, 9u, 9u, 9u, 6u,	  // U
						       9u, 9u, 9u, 9u, 6u, 6u,	  // V
						       9u, 9u, 9u, 15u, 15u, 9u,  // W
						       9u, 9u, 6u, 6u, 9u, 9u,	  // X
						       9u, 9u, 6u, 4u, 4u, 4u,	  // Y
						       15u, 1u, 2u, 4u, 8u, 15u	  // Z
	);
	if ( ch < 0 || ch >= 26 || row < 0 || row >= 6 ) return 0u;
	return FONT_AZ[ ch * 6 + row ];
}

float sampleAlphaGlyph( int ch, ivec2 lp ) {
	if ( lp.x < 0 || lp.x >= 4 || lp.y < 0 || lp.y >= 6 ) return 0.0;
	uint bits = getAlphaRowBits( ch, lp.y );
	return float( ( bits >> uint( 3 - lp.x ) ) & 1u );
}

vec2 vdNdToPx( vec2 vdNd, vec2 res ) {
	float u = ( 90.0 - vdNd.x ) / ( 90.0 - 15.0 );
	float v = ( 2.00 - vdNd.y ) / ( 2.00 - 1.45 );
	return vec2( u * res.x, v * res.y );
}

float sdSegPx( vec2 p, vec2 a, vec2 b ) {
	vec2 pa = p - a, ba = b - a;
	float h = clamp( dot( pa, ba ) / max( 1e-6, dot( ba, ba ) ), 0.0, 1.0 );
	return length( pa - ba * h );
}

bool pointInPoly( vec2 pt, int startIdx, int count ) {
	bool inside = false;
	for ( int i = 0, j = count - 1; i < count; j = i++ ) {
		vec2 vi = POLY_VERTS[ startIdx + i ];
		vec2 vj = POLY_VERTS[ startIdx + j ];
		if ( ( ( vi.y > pt.y ) != ( vj.y > pt.y ) ) && ( pt.x < ( vj.x - vi.x ) * ( pt.y - vi.y ) / ( vj.y - vi.y ) + vi.x ) ) {
			inside = !inside;
		}
	}
	return inside;
}

vec3 drawRegionBadge( vec3 baseCol, vec2 fragPx, vec2 centerPx, int c0, int c1, bool isHov ) {
	int charCount = ( c1 >= 0 ) ? 2 : 1;
	vec2 boxSize = vec2( float( charCount * 5 + 5 ), 10.0 );
	vec2 boxPos = round( centerPx - boxSize * 0.5 );
	vec2 rel = fragPx - boxPos;
	if ( rel.x < 0.0 || rel.y < 0.0 || rel.x >= boxSize.x || rel.y >= boxSize.y ) return baseCol;

	vec3 bg = isHov ? vec3( 1.00, 0.92, 0.28 ) : vec3( 0.96, 0.97, 0.99 );
	vec3 bdr = vec3( 0.08, 0.10, 0.14 );
	bool edge = ( rel.x < 1.0 || rel.y < 1.0 || rel.x >= boxSize.x - 1.0 || rel.y >= boxSize.y - 1.0 );
	vec3 outC = edge ? bdr : mix( baseCol, bg, 0.90 );

	ivec2 tp = ivec2( floor( rel - vec2( 3.0, 2.0 ) ) );
	if ( tp.y >= 0 && tp.y < 6 && tp.x >= 0 ) {
		int ci = tp.x / 5;
		int gx = tp.x % 5;
		if ( ci < charCount && gx < 4 ) {
			int ch = ( ci == 0 ) ? c0 : c1;
			if ( sampleAlphaGlyph( ch, ivec2( gx, tp.y ) ) > 0.5 ) outC = vec3( 0.04, 0.05, 0.08 );
		}
	}
	return outC;
}

void main() {
	vec2 res = vec2( float( pc.param1 & 0xFFFFu ), float( ( pc.param1 >> 16u ) & 0xFFFFu ) );
	res = max( res, vec2( 1.0 ) );
	vec2 fragPx = gl_FragCoord.xy;
	float vd = mix( 90.0, 15.0, fragPx.x / res.x );
	float nd = mix( 2.00, 1.45, fragPx.y / res.y );
	vec2 pt = vec2( vd, nd );
	int hitRegion = -1;
	float minEdgePx = 1e9;
	for ( int r = 0; r < 28; ++r ) {
		int startIdx = POLY_RANGES[ r ].x;
		int count = POLY_RANGES[ r ].y;
		if ( hitRegion < 0 && pointInPoly( pt, startIdx, count ) ) {
			hitRegion = r;
		}
		for ( int i = 0; i < count; ++i ) {
			vec2 p0 = vdNdToPx( POLY_VERTS[ startIdx + i ], res );
			vec2 p1 = vdNdToPx( POLY_VERTS[ startIdx + ( ( i + 1 ) % count ) ], res );
			minEdgePx = min( minEdgePx, sdSegPx( fragPx, p0, p1 ) );
		}
	}
	vec3 col = ( hitRegion >= 0 ) ? REGION_COLORS[ hitRegion ] : vec3( 0.92, 0.93, 0.95 );
	// Subtle grid dots at Vd multiples of 5 and nd multiples of 0.05
	vec2 nearestGrid = vec2( round( vd / 5.0 ) * 5.0, round( nd / 0.05 ) * 0.05 );
	vec2 gridPx = vdNdToPx( nearestGrid, res );
	float dotDist = length( fragPx - gridPx );
	if ( dotDist < 1.35 ) {
		float lum = dot( col, vec3( 0.299, 0.587, 0.114 ) );
		vec3 dotCol = ( lum < 0.45 ) ? vec3( 0.55, 0.65, 0.85 ) : vec3( 0.45, 0.48, 0.54 );
		col = mix( col, dotCol, smoothstep( 1.35, 0.4, dotDist ) * 0.75 );
	}
	// Highlight hovered region from GPU pick ID feedback
	int hov = int( pc.param0 );
	if ( markerVdNd.z > 0.5 ) {
		for ( int r = 0; r < 28; ++r ) {
			if ( pointInPoly( markerVdNd.xy, POLY_RANGES[ r ].x, POLY_RANGES[ r ].y ) ) {
				hov = r;
				break;
			}
		}
	}
	if ( hitRegion >= 0 && hitRegion == hov ) {
		col = mix( col, vec3( 1.0, 0.96, 0.55 ), 0.30 );
		float hovEdge = 1e9;
		int sIdx = POLY_RANGES[ hitRegion ].x;
		int cnt = POLY_RANGES[ hitRegion ].y;
		for ( int i = 0; i < cnt; ++i ) {
			vec2 p0 = vdNdToPx( POLY_VERTS[ sIdx + i ], res );
			vec2 p1 = vdNdToPx( POLY_VERTS[ sIdx + ( ( i + 1 ) % cnt ) ], res );
			hovEdge = min( hovEdge, sdSegPx( fragPx, p0, p1 ) );
		}
		col = mix( col, vec3( 1.0, 0.86, 0.15 ), smoothstep( 2.6, 0.8, hovEdge ) );
	}
	// Crisp dark polygon boundaries & outer frame
	col = mix( col, vec3( 0.06, 0.07, 0.10 ), smoothstep( 1.35, 0.35, minEdgePx ) * 0.92 );
	// Crown / Flint glass boundary divider: (50, 2.00) -> (50, 1.60) -> (55, 1.60) -> (55, 1.45)
	vec2 cf0 = vdNdToPx( vec2( 50.0, 2.00 ), res );
	vec2 cf1 = vdNdToPx( vec2( 50.0, 1.60 ), res );
	vec2 cf2 = vdNdToPx( vec2( 55.0, 1.60 ), res );
	vec2 cf3 = vdNdToPx( vec2( 55.0, 1.45 ), res );
	float dCrownFlint = min( sdSegPx( fragPx, cf0, cf1 ), min( sdSegPx( fragPx, cf1, cf2 ), sdSegPx( fragPx, cf2, cf3 ) ) );
	col = mix( col, vec3( 0.06, 0.07, 0.10 ), smoothstep( 3.2, 2.1, dCrownFlint ) );
	col = mix( col, vec3( 0.96, 0.97, 0.99 ), smoothstep( 1.9, 0.9, dCrownFlint ) );
	float frameDist = min( min( fragPx.x, res.x - fragPx.x ), min( fragPx.y, res.y - fragPx.y ) );
	col = mix( col, vec3( 0.06, 0.07, 0.10 ), smoothstep( 1.5, 0.5, frameDist ) );
	// Integrated shader-rendered region badges (A..BB)
	for ( int r = 0; r < 28; ++r ) {
		vec4 lbl = REGION_LABELS[ r ];
		vec2 lblPx = vdNdToPx( lbl.xy, res );
		col = drawRegionBadge( col, fragPx, lblPx, int( lbl.z ), int( lbl.w ), ( r == hov ) );
	}
	// Red crosshair (13px wide arms = +/-6px, center dot, clear gap, 3.5px radius outer ring)
	if ( markerVdNd.z > 0.5 ) {
		vec2 mPx = vdNdToPx( markerVdNd.xy, res );
		vec2 dPx = fragPx - mPx;
		float dist = length( dPx );
		float dotMask = smoothstep( 1.35, 0.65, dist );
		float ring = smoothstep( 1.15, 0.25, abs( dist - 3.5 ) );
		float armGap = step( 4.0, dist );
		float armH = step( abs( dPx.y ), 0.65 ) * step( abs( dPx.x ), 6.5 ) * armGap;
		float armV = step( abs( dPx.x ), 0.65 ) * step( abs( dPx.y ), 6.5 ) * armGap;
		float mask = clamp( max( max( armH, armV ), max( dotMask, ring ) ), 0.0, 1.0 );
		col = mix( col, vec3( 0.96, 0.14, 0.18 ), mask );
	}

	outColor = vec4( col, 1.0 );
	outPickId = ( hitRegion >= 0 ) ? uint( hitRegion + 1 ) : 0u;
}
