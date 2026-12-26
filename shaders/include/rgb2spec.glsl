#ifndef VIOLET_RGB2SPEC_GLSL
#define VIOLET_RGB2SPEC_GLSL

layout( set = 1, binding = 8, std430 ) readonly buffer Rgb2SpecLut {
	uint r2sRes;
	uint r2sPad0;
	uint r2sPad1;
	uint r2sPad2;
	float r2sData[];
};

float evalRgb2Spec( vec3 rgb, float lambdaNm ) {
	if ( r2sRes == 0u ) return dot( rgb, vec3( 0.2126, 0.7152, 0.0722 ) );
	rgb = clamp( rgb, vec3( 0.0 ), vec3( 1.0 ) );
	if ( abs( rgb.r - rgb.g ) < 1e-6 && abs( rgb.g - rgb.b ) < 1e-6 ) return rgb.r;
	int i = ( rgb.g >= rgb.r ) ? 1 : 0;
	if ( rgb.b >= rgb[ i ] ) i = 2;
	float z = rgb[ i ];
	if ( z <= 1e-6 ) return 0.0;
	float scale = float( r2sRes - 1u ) / z;
	float x = rgb[ ( i + 1 ) % 3 ] * scale;
	float y = rgb[ ( i + 2 ) % 3 ] * scale;
	uint xi = min( uint( x ), r2sRes - 2u ), yi = min( uint( y ), r2sRes - 2u );
	float x1 = x - float( xi ), x0 = 1.0 - x1, y1 = y - float( yi ), y0 = 1.0 - y1;
	uint zi = 0u;
	while ( zi + 2u < r2sRes && r2sData[ zi + 1u ] <= z )
		++zi;
	float z1 = clamp( ( z - r2sData[ zi ] ) / max( 1e-6, r2sData[ zi + 1u ] - r2sData[ zi ] ), 0.0, 1.0 );
	float z0 = 1.0 - z1;
	uint off = r2sRes + ( ( uint( i ) * r2sRes + zi ) * r2sRes + yi ) * r2sRes * 3u + xi * 3u;
	uint dx = 3u, dy = 3u * r2sRes, dz = 3u * r2sRes * r2sRes;
	vec3 c = ( ( vec3( r2sData[ off ], r2sData[ off + 1u ], r2sData[ off + 2u ] ) * x0 + vec3( r2sData[ off + dx ], r2sData[ off + dx + 1u ], r2sData[ off + dx + 2u ] ) * x1 ) * y0 + ( vec3( r2sData[ off + dy ], r2sData[ off + dy + 1u ], r2sData[ off + dy + 2u ] ) * x0 + vec3( r2sData[ off + dy + dx ], r2sData[ off + dy + dx + 1u ], r2sData[ off + dy + dx + 2u ] ) * x1 ) * y1 ) * z0 + ( ( vec3( r2sData[ off + dz ], r2sData[ off + dz + 1u ], r2sData[ off + dz + 2u ] ) * x0 + vec3( r2sData[ off + dz + dx ], r2sData[ off + dz + dx + 1u ], r2sData[ off + dz + dx + 2u ] ) * x1 ) * y0 + ( vec3( r2sData[ off + dz + dy ], r2sData[ off + dz + dy + 1u ], r2sData[ off + dz + dy + 2u ] ) * x0 + vec3( r2sData[ off + dz + dy + dx ], r2sData[ off + dz + dy + dx + 1u ], r2sData[ off + dz + dy + dx + 2u ] ) * x1 ) * y1 ) * z1;
	float poly = fma( fma( c.x, lambdaNm, c.y ), lambdaNm, c.z );
	return clamp( fma( 0.5 * poly, inversesqrt( fma( poly, poly, 1.0 ) ), 0.5 ), 0.0, 1.0 );
}
#endif
