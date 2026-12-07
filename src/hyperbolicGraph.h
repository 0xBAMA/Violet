#ifndef HYPERBOLICGRAPH_H
#define HYPERBOLICGRAPH_H
#include "lineRenderer.h"
#include "sphereRenderer.h"
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <vector>

struct hGraphNode_t {
int parent = -1; int depth = 0; float baseRadius = 0.024f;
glm::vec3 restPos{ 0.0f }; glm::vec3 pos{ 0.0f }; glm::vec3 vel{ 0.0f }; glm::vec3 color{ 0.6f, 0.9f, 0.25f };
};
struct hGraphEdge_t { int a = 0; int b = 0; bool isTree = true; };

struct hyperbolicGraph_t {
std::vector< hGraphNode_t > nodes; std::vector< hGraphEdge_t > edges;
glm::vec3 focus{ 0.0f }; glm::vec3 focusVel{ 0.0f };
float yaw = 0.25f, pitch = 0.18f, sphereScale = 0.88f;
float springK = 28.0f, damping = 4.2f, jiggleAmp = 0.018f;
std::vector< spherePoint_t > sphereScratch; std::vector< lineVert_t > lineScratch;

static glm::vec3 mobiusAdd( glm::vec3 a, glm::vec3 b ) {
float a2 = glm::dot( a, a ), b2 = glm::dot( b, b ), ab = glm::dot( a, b );
float denom = std::max( 1e-5f, 1.0f + 2.0f * ab + a2 * b2 );
return ( ( 1.0f + 2.0f * ab + b2 ) * a + ( 1.0f - a2 ) * b ) / denom;
}

void generateTree( int maxDepth = 4, int branchMin = 5, int branchMax = 11, uint32_t seed = 1337u ) {
nodes.clear(); edges.clear(); focus = focusVel = glm::vec3( 0.0f );
std::mt19937 rng( seed );
std::uniform_int_distribution< int > bDist( branchMin, branchMax );
std::uniform_real_distribution< float > u01( 0.0f, 1.0f );
nodes.push_back( { -1, 0, 0.032f, glm::vec3( 0.0f ), glm::vec3( 0.0f ), glm::vec3( 0.0f ), glm::vec3( 0.95f, 0.92f, 0.35f ) } );

auto build = [&]( auto& self, int pIdx, glm::vec3 dir, float coneAngle, int depth ) -> void {
if ( depth >= maxDepth ) return;
int count = ( depth == 0 ) ? std::max( 7, branchMax ) : bDist( rng );
glm::vec3 up = ( std::abs( dir.y ) < 0.95f ) ? glm::vec3( 0, 1, 0 ) : glm::vec3( 1, 0, 0 );
glm::vec3 t1 = glm::normalize( glm::cross( dir, up ) ), t2 = glm::cross( dir, t1 );
float hDist = std::tanh( 0.42f * float( depth + 1 ) );
for ( int i = 0; i < count; ++i ) {
float phi = 6.2831853f * ( float( i ) + 0.5f ) / float( count );
float ring = ( depth == 0 ) ? std::acos( 1.0f - 2.0f * ( float( i ) + 0.5f ) / float( count ) )
                            : coneAngle * ( 0.65f + 0.35f * u01( rng ) );
glm::vec3 cDir = glm::normalize( dir * std::cos( ring ) + ( t1 * std::cos( phi ) + t2 * std::sin( phi ) ) * std::sin( ring ) );
glm::vec3 p = cDir * hDist;
float t = float( depth + 1 ) / float( maxDepth );
glm::vec3 col = glm::mix( glm::vec3( 0.96f, 0.90f, 0.22f ), glm::vec3( 0.24f, 0.72f, 0.30f ), t * ( 0.7f + 0.3f * u01( rng ) ) );
int id = int( nodes.size() );
nodes.push_back( { pIdx, depth + 1, glm::mix( 0.026f, 0.014f, t ), p, p, glm::vec3( 0.0f ), col } );
edges.push_back( { pIdx, id, true } );
self( self, id, cDir, coneAngle * 0.52f, depth + 1 );
}
};
build( build, 0, glm::vec3( 0.0f, 1.0f, 0.0f ), 0.92f, 0 );
for ( size_t i = 2; i < nodes.size(); i += 17 ) {
int j = int( ( i * 31 + 7 ) % nodes.size() );
if ( j != int( i ) && nodes[ i ].depth == nodes[ j ].depth ) edges.push_back( { int( i ), j, false } );
}
}

void impulse( float strength = 0.45f ) {
for ( size_t i = 1; i < nodes.size(); ++i ) {
float f = float( i );
glm::vec3 kick( std::sin( f * 1.7f ), std::cos( f * 2.3f ), std::sin( f * 3.1f ) );
nodes[ i ].vel += kick * strength * ( 0.3f + 0.2f * float( nodes[ i ].depth ) );
}
}

void update( float dt, float time ) {
dt = std::clamp( dt, 0.001f, 0.033f );
yaw += dt * 0.22f;
// Gently orbit focus inside the Poincaré ball so branches flow through the magnified center
glm::vec3 targetFocus( 0.48f * std::sin( time * 0.37f ), 0.38f * std::cos( time * 0.29f ), 0.45f * std::sin( time * 0.23f + 1.1f ) );
focus = glm::mix( focus, targetFocus, std::min( 1.0f, dt * 1.8f ) );

for ( size_t i = 1; i < nodes.size(); ++i ) {
auto& n = nodes[ i ];
glm::vec3 wave( std::sin( time * 2.4f + float( i ) * 0.31f ), std::cos( time * 2.1f + float( i ) * 0.47f ), std::sin( time * 1.9f + float( i ) * 0.19f ) );
glm::vec3 target = n.restPos + wave * jiggleAmp * float( n.depth );
glm::vec3 acc = ( target - n.pos ) * springK - n.vel * damping;
n.vel += acc * dt;
n.pos += n.vel * dt;
float len = glm::length( n.pos );
if ( len > 0.96f ) n.pos *= ( 0.96f / len );
}
}

void buildPrimitives( sphereRenderer_t& spheres, lineRenderer_t& lines ) {
glm::mat3 rot = glm::mat3( glm::rotate( glm::rotate( glm::mat4( 1.0f ), pitch, glm::vec3( 1, 0, 0 ) ), yaw, glm::vec3( 0, 1, 0 ) ) );
sphereScratch.resize( nodes.size() );
std::vector< glm::vec3 > proj( nodes.size() );

for ( size_t i = 0; i < nodes.size(); ++i ) {
glm::vec3 h = mobiusAdd( -focus, nodes[ i ].pos );
glm::vec3 p = ( rot * h ) * sphereScale;
proj[ i ] = p;
float r2 = glm::dot( h, h );
float mag = std::max( 0.08f, 1.0f - r2 ); // Hyperbolic fisheye magnification: shrinks to 0 at boundary
float alpha = std::clamp( 0.30f + 0.70f * mag, 0.20f, 1.0f );
sphereScratch[ i ] = { glm::vec4( p, nodes[ i ].baseRadius * mag * 1.35f ), glm::vec4( nodes[ i ].color, alpha ) };
}

lineScratch.clear();
lineScratch.reserve( edges.size() * 2 + 3 * 96 * 2 );
for ( const auto& e : edges ) {
glm::vec3 ca = nodes[ e.a ].color * ( e.isTree ? 0.55f : 0.28f );
glm::vec3 cb = nodes[ e.b ].color * ( e.isTree ? 0.55f : 0.28f );
float al = e.isTree ? 0.85f : 0.32f;
lineScratch.push_back( { glm::vec4( proj[ e.a ], 1.0f ), glm::vec4( ca, al ) } );
lineScratch.push_back( { glm::vec4( proj[ e.b ], 1.0f ), glm::vec4( cb, al ) } );
}

// Three orthogonal Poincaré boundary great circles (signature Walrus reference sphere)
constexpr int SEGS = 96;
const glm::vec4 ringCol( 0.24f, 0.52f, 0.32f, 0.55f );
for ( int plane = 0; plane < 3; ++plane ) {
for ( int s = 0; s < SEGS; ++s ) {
float a0 = 6.2831853f * float( s ) / float( SEGS );
float a1 = 6.2831853f * float( s + 1 ) / float( SEGS );
glm::vec3 q0 = ( plane == 0 ) ? glm::vec3( std::cos( a0 ), std::sin( a0 ), 0 ) : ( plane == 1 ) ? glm::vec3( std::cos( a0 ), 0, std::sin( a0 ) ) : glm::vec3( 0, std::cos( a0 ), std::sin( a0 ) );
glm::vec3 q1 = ( plane == 0 ) ? glm::vec3( std::cos( a1 ), std::sin( a1 ), 0 ) : ( plane == 1 ) ? glm::vec3( std::cos( a1 ), 0, std::sin( a1 ) ) : glm::vec3( 0, std::cos( a1 ), std::sin( a1 ) );
lineScratch.push_back( { glm::vec4( ( rot * q0 ) * sphereScale, 1.0f ), ringCol } );
lineScratch.push_back( { glm::vec4( ( rot * q1 ) * sphereScale, 1.0f ), ringCol } );
}
}
spheres.upload( sphereScratch );
lines.upload( lineScratch );
}
};
#endif