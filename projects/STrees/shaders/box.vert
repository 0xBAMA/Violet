#version 450
layout( set = 1, binding = 0 ) uniform CameraUBO {
	mat4 viewProj;
	vec4 camRight;
	vec4 camUp;
	vec4 eyePos;
}
cam;
layout( location = 0 ) out vec4 outColor;

void main() {
	const vec3 corners[ 8 ] =
	    vec3[ 8 ]( vec3( -0.85, -0.38, -0.85 ), vec3( 0.85, -0.38, -0.85 ), vec3( 0.85, -0.38, 0.85 ), vec3( -0.85, -0.38, 0.85 ),
		       vec3( -0.85, 0.38, -0.85 ), vec3( 0.85, 0.38, -0.85 ), vec3( 0.85, 0.38, 0.85 ), vec3( -0.85, 0.38, 0.85 ) );
	const uint edges[ 24 ] = uint[ 24 ]( 0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6, 6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7 );
	uint vid	       = uint( gl_VertexIndex );
	vec3 pos	       = vec3( 0.0 );
	vec4 col	       = vec4( 0.55, 0.45, 0.85, 0.55 );
	if ( vid < 24u ) {
		pos = corners[ edges[ vid ] ];
	} else {
		uint gid  = vid - 24u;
		uint line = gid / 2u;
		uint endp = gid % 2u;
		bool zDir = ( line >= 17u );
		uint idx  = zDir ? ( line - 17u ) : line;
		float u	  = -0.85 + float( idx ) * ( 1.70 / 16.0 );
		float v	  = ( endp == 0u ) ? -0.85 : 0.85;
		pos	  = zDir ? vec3( u, -0.38, v ) : vec3( v, -0.38, u );
		col	  = vec4( 0.30, 0.25, 0.48, 0.28 );
	}
	vec4 clp    = cam.viewProj * vec4( pos, 1.0 );
	clp.z	    = clp.w - clp.z;
	gl_Position = clp;
	outColor    = col;
}
