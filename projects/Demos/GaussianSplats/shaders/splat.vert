#version 450
struct GaussianSplatPacked {
	vec4 centroidOpacity;
	vec4 harmonics[ 16 ];
	vec4 scale;
	vec4 rotation;
};
layout( set = 1, binding = 0, std430 ) readonly buffer indexBuffer {
	uint indices[];
};
layout( set = 1, binding = 1, std430 ) readonly buffer vertexBuffer {
	GaussianSplatPacked splatVertices[];
};
struct splatsConfig_t {
	uint indexOrderSelect, numSplats, renderMode, pad1;
	mat4 viewMatrix, projMatrix, invViewProj;
	ivec2 splatFramebufferSize;
	vec2 pad2;
	vec4 cameraPosition;
};
layout( set = 1, binding = 2, std140 ) uniform configBuffer {
	splatsConfig_t splatConfig;
};
layout( location = 0 ) out vec2 splatCoord;
layout( location = 1 ) out vec3 splatColor;
layout( location = 2 ) out float splatOpacity;
layout( location = 3 ) out float splatDepth;
layout( location = 4 ) flat out uint splatMode;

vec3 SHCoeff( uint idx, int c ) {
	return splatVertices[ idx ].harmonics[ c ].xyz;
}
vec3 evalSH( uint i, vec3 d ) {
	float x = d.x, y = d.y, z = d.z;
	// clang-format off
	vec3 rgb = 0.28209479 * SHCoeff( i, 0 ) + 0.48860251 * ( -y * SHCoeff( i, 1 ) + z * SHCoeff( i, 2 ) - x * SHCoeff( i, 3 ) ) +
	    1.09254843 * ( x * y * SHCoeff( i, 4 ) - y * z * SHCoeff( i, 5 ) - x * z * SHCoeff( i, 7 ) ) +
	    0.31539157 * ( 2.0 * z * z - x * x - y * y ) * SHCoeff( i, 6 ) + 0.54627422 * ( x * x - y * y ) * SHCoeff( i, 8 ) -
	    0.59004359 * y * ( 3.0 * x * x - y * y ) * SHCoeff( i, 9 ) + 2.89061144 * x * y * z * SHCoeff( i, 10 ) -
	    0.45704580 * y * ( 4.0 * z * z - x * x - y * y ) * SHCoeff( i, 11 ) +
	    0.37317633 * z * ( 2.0 * z * z - 3.0 * x * x - 3.0 * y * y ) * SHCoeff( i, 12 ) -
	    0.45704580 * x * ( 4.0 * z * z - x * x - y * y ) * SHCoeff( i, 13 ) + 1.44530572 * z * ( x * x - y * y ) * SHCoeff( i, 14 ) -
	    0.59004359 * x * ( x * x - 3.0 * y * y ) * SHCoeff( i, 15 );
	// clang-format on

	return clamp( rgb + vec3( 0.5 ), 0.0, 1.0 );
}
mat3 quatToMat3( vec4 q ) {
	q = normalize( q );
	float w = q.x, x = q.y, y = q.z, z = q.w;
	// clang-format off
	return mat3( 1.0 - 2.0 * ( y * y + z * z ), 2.0 * ( x * y + w * z ), 2.0 * ( x * z - w * y ), 2.0 * ( x * y - w * z ),
		     1.0 - 2.0 * ( x * x + z * z ), 2.0 * ( y * z + w * x ), 2.0 * ( x * z + w * y ), 2.0 * ( y * z - w * x ),
		     1.0 - 2.0 * ( x * x + y * y ) );
	// clang-format on
}

void main() {
	uint off = uint( gl_VertexIndex ) / 6u;
	if ( off >= splatConfig.numSplats ) {
		gl_Position = vec4( 2.0 );
		return;
	}
	uint sel = indices[ splatConfig.numSplats * splatConfig.indexOrderSelect + off ];
	GaussianSplatPacked sp = splatVertices[ sel ];
	const vec2 qc[ 6 ] = vec2[ 6 ]( vec2( 1, -1 ), vec2( -1, -1 ), vec2( 1, 1 ), vec2( -1, -1 ), vec2( 1, 1 ), vec2( -1, 1 ) );
	vec2 corner = qc[ uint( gl_VertexIndex ) % 6u ];

	vec4 cam4 = splatConfig.viewMatrix * vec4( sp.centroidOpacity.xyz, 1.0 );
	vec4 clip = splatConfig.projMatrix * cam4;
	float depth = -cam4.z; // positive forward distance in right-handed view space
	if ( clip.w <= 0.001 || depth <= 0.05 ) {
		gl_Position = vec4( 2.0 );
		splatOpacity = 0.0;
		return;
	}

	vec3 sig = exp( clamp( sp.scale.xyz, vec3( -12.0 ), vec3( 4.0 ) ) );
	mat3 rs = quatToMat3( sp.rotation ) * mat3( sig.x, 0, 0, 0, sig.y, 0, 0, 0, sig.z );
	mat3 cov3D = rs * transpose( rs );

	float tanHalfFovX = 1.0 / abs( splatConfig.projMatrix[ 0 ][ 0 ] );
	float tanHalfFovY = 1.0 / abs( splatConfig.projMatrix[ 1 ][ 1 ] );
	float fx = float( splatConfig.splatFramebufferSize.x ) / ( 2.0 * tanHalfFovX );
	float fy = float( splatConfig.splatFramebufferSize.y ) / ( 2.0 * tanHalfFovY );

	// Clamp view-space XY to 1.3x frustum bounds (3DGS EWA anti-explosion guard)
	float limX = 1.3 * tanHalfFovX;
	float limY = 1.3 * tanHalfFovY;
	vec3 tPos = vec3( clamp( cam4.x / depth, -limX, limX ) * depth, clamp( cam4.y / depth, -limY, limY ) * depth, depth );

	float invZ = 1.0 / tPos.z;
	float invZ2 = invZ * invZ;
	// In GLSL column-major: W[col][row]. Row 2 is view-space Z, negated so +Z points forward into the scene.
	// Row 1 is negated to match Vulkan Y-down clip space (proj[1][1] < 0).
	mat3 J = mat3( fx * invZ, 0.0, 0.0, 0.0, fy * invZ, 0.0, -fx * tPos.x * invZ2, -fy * tPos.y * invZ2, 0.0 );
	mat3 W = mat3( splatConfig.viewMatrix );
	W[ 0 ][ 1 ] = -W[ 0 ][ 1 ];
	W[ 1 ][ 1 ] = -W[ 1 ][ 1 ];
	W[ 2 ][ 1 ] = -W[ 2 ][ 1 ];
	W[ 0 ][ 2 ] = -W[ 0 ][ 2 ];
	W[ 1 ][ 2 ] = -W[ 1 ][ 2 ];
	W[ 2 ][ 2 ] = -W[ 2 ][ 2 ];
	mat3 T = J * W;
	mat3 cov2D = T * cov3D * transpose( T );

	float a = cov2D[ 0 ][ 0 ] + 0.3, b = cov2D[ 1 ][ 0 ], d = cov2D[ 1 ][ 1 ] + 0.3;
	float mid = 0.5 * ( a + d ), rad = sqrt( max( mid * mid - ( a * d - b * b ), 0.0 ) );
	float l1 = max( mid + rad, 0.01 ), l2 = max( mid - rad, 0.01 );
	vec2 dir1 = abs( b ) > 1e-5 ? normalize( vec2( b, l1 - a ) ) : ( a >= d ? vec2( 1, 0 ) : vec2( 0, 1 ) );
	vec2 dir2 = vec2( -dir1.y, dir1.x );

	vec2 pxOff = corner.x * min( 3.0 * sqrt( l1 ), 512.0 ) * dir1 + corner.y * min( 3.0 * sqrt( l2 ), 512.0 ) * dir2;
	vec3 ndc = clip.xyz / clip.w;
	float vkZ = clamp( ndc.z, 0.0001, 0.9999 ); // remap OpenGL [-1,1] NDC z to Vulkan [0,1]
	gl_Position = vec4( ndc.xy + pxOff / ( vec2( splatConfig.splatFramebufferSize ) * 0.5 ), vkZ, 1.0 );
	splatDepth = vkZ;
	splatCoord = corner;
	vec3 dcCol = clamp( 0.28209479 * SHCoeff( sel, 0 ) + vec3( 0.5 ), 0.0, 1.0 );
	splatColor = ( splatConfig.renderMode == 2u ) ? dcCol : evalSH( sel, normalize( sp.centroidOpacity.xyz - splatConfig.cameraPosition.xyz ) );
	splatMode = splatConfig.renderMode;
	splatOpacity = 1.0 / ( 1.0 + exp( -sp.centroidOpacity.a ) );
}
