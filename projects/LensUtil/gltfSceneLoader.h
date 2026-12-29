#ifndef GLTFSCENELOADER_H
#define GLTFSCENELOADER_H

#include "bvhSystem.h"
#include "consoleUI.h"
#include "vk/textureManager.h"
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_NO_EXTERNAL_IMAGE
#include <tiny_gltf.h>
#include <vector>

struct gltfSceneCache_t {
	bool loaded = false;
	std::vector< tinybvh::BVH::BVHNode > tlasNodes;
	std::vector< bvhGpuInstance_t > tlasInsts;
	std::vector< tinybvh::BVH::BVHNode > blasNodes;
	std::vector< bvhPrimitive_t > blasPrims;
	glm::vec3 worldMin{ -460.0f, -190.0f, -435.0f }, worldMax{ 460.0f, 290.0f, 485.0f };

	static glm::mat4 nodeLocalMatrix( const tinygltf::Node& node ) {
		if ( node.matrix.size() == 16 ) return glm::make_mat4( node.matrix.data() );
		glm::vec3 t = ( node.translation.size() == 3 ) ? glm::vec3( node.translation[ 0 ], node.translation[ 1 ], node.translation[ 2 ] ) : glm::vec3( 0.0f );
		glm::quat r = ( node.rotation.size() == 4 ) ? glm::quat( float( node.rotation[ 3 ] ), float( node.rotation[ 0 ] ), float( node.rotation[ 1 ] ), float( node.rotation[ 2 ] ) ) : glm::quat( 1.0f, 0.0f, 0.0f, 0.0f );
		glm::vec3 s = ( node.scale.size() == 3 ) ? glm::vec3( node.scale[ 0 ], node.scale[ 1 ], node.scale[ 2 ] ) : glm::vec3( 1.0f );
		return glm::translate( glm::mat4( 1.0f ), t ) * glm::mat4_cast( r ) * glm::scale( glm::mat4( 1.0f ), s );
	}
	bool ensureLoaded( const std::filesystem::path& gltfPath, textureManager_t* texMgr ) {
		if ( loaded ) return !tlasInsts.empty();
		loaded = true;
		tinygltf::Model model;
		tinygltf::TinyGLTF loader;
		std::string err, warn;
		loader.SetImageLoader(
		    []( tinygltf::Image* img, const int, std::string*, std::string*, int, int, const unsigned char* bytes, int size, void* ) -> bool {
			    int w = 0, h = 0, ch = 0;
			    if ( unsigned char* data = stbi_load_from_memory( bytes, size, &w, &h, &ch, 4 ) ) {
				    img->width = w;
				    img->height = h;
				    img->component = 4;
				    img->bits = 8;
				    img->pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE;
				    img->image.assign( data, data + size_t( w ) * size_t( h ) * 4 );
				    stbi_image_free( data );
				    return true;
			    }
			    return false;
		    },
		    nullptr );
		bool ok = ( gltfPath.extension() == ".glb" || gltfPath.extension() == ".GLB" ) ? loader.LoadBinaryFromFile( &model, &err, &warn, gltfPath.string() ) : loader.LoadASCIIFromFile( &model, &err, &warn, gltfPath.string() );
		if ( !ok ) {
			VIOLET_ERR( "GLTF load failed: {}", err );
			return false;
		}
		std::vector< uint32_t > texIds( model.textures.size(), bindless::INVALID_HANDLE );
		for ( size_t t = 0; t < model.textures.size(); ++t ) {
			int src = model.textures[ t ].source;
			if ( texMgr && src >= 0 && src < int( model.images.size() ) && !model.images[ src ].image.empty() ) {
				const auto& im = model.images[ src ];
				texIds[ t ] = texMgr->uploadRGBA8( fmt::format( "gltfTex_{}", t ), image4u_t{ uint32_t( im.width ), uint32_t( im.height ), im.image.data() }, false );
			}
		}
		struct meshBlasInfo_t {
			uint32_t nodeOff = 0, primOff = 0;
			glm::vec3 bMin{ 0.0f }, bMax{ 0.0f };
			bool valid = false;
		};
		std::vector< meshBlasInfo_t > meshBlas( model.meshes.size() );
		std::vector< tinybvh::bvhvec4 > aabbBuf;
		std::vector< bvhPrimitive_t > meshPrims;
		for ( size_t m = 0; m < model.meshes.size(); ++m ) {
			meshPrims.clear();
			glm::vec3 mMin( 1e30f ), mMax( -1e30f );
			for ( const auto& prim : model.meshes[ m ].primitives ) {
				if ( prim.mode != TINYGLTF_MODE_TRIANGLES && prim.mode != -1 ) continue;
				auto posIt = prim.attributes.find( "POSITION" );
				if ( posIt == prim.attributes.end() ) continue;
				const auto& posAcc = model.accessors[ posIt->second ];
				const auto& posView = model.bufferViews[ posAcc.bufferView ];
				const uint8_t* posBase = model.buffers[ posView.buffer ].data.data() + posView.byteOffset + posAcc.byteOffset;
				size_t posStride = posAcc.ByteStride( posView ) ? posAcc.ByteStride( posView ) : 12;
				const uint8_t* uvBase = nullptr;
				size_t uvStride = 8;
				int uvComp = TINYGLTF_COMPONENT_TYPE_FLOAT;
				if ( auto uvIt = prim.attributes.find( "TEXCOORD_0" ); uvIt != prim.attributes.end() ) {
					const auto& uvAcc = model.accessors[ uvIt->second ];
					const auto& uvView = model.bufferViews[ uvAcc.bufferView ];
					uvBase = model.buffers[ uvView.buffer ].data.data() + uvView.byteOffset + uvAcc.byteOffset;
					uvStride = uvAcc.ByteStride( uvView ) ? uvAcc.ByteStride( uvView ) : 8;
					uvComp = uvAcc.componentType;
				}
				const uint8_t* colBase = nullptr;
				size_t colStride = 12;
				int colComp = TINYGLTF_COMPONENT_TYPE_FLOAT;
				if ( auto colIt = prim.attributes.find( "COLOR_0" ); colIt != prim.attributes.end() ) {
					const auto& colAcc = model.accessors[ colIt->second ];
					const auto& colView = model.bufferViews[ colAcc.bufferView ];
					colBase = model.buffers[ colView.buffer ].data.data() + colView.byteOffset + colAcc.byteOffset;
					colComp = colAcc.componentType;
					size_t defS = ( colComp == TINYGLTF_COMPONENT_TYPE_FLOAT ? 4 : ( colComp == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT ? 2 : 1 ) ) * ( colAcc.type == TINYGLTF_TYPE_VEC4 ? 4 : 3 );
					colStride = colAcc.ByteStride( colView ) ? colAcc.ByteStride( colView ) : defS;
				}
				glm::vec3 tint( 0.85f );
				uint32_t texId = 0xFFFFu;
				uint32_t gTag = 3900u;
				if ( prim.material >= 0 && prim.material < int( model.materials.size() ) ) {
					const auto& mat = model.materials[ prim.material ];
					const auto& pbr = mat.pbrMetallicRoughness;
					if ( pbr.baseColorFactor.size() >= 3 ) tint = { float( pbr.baseColorFactor[ 0 ] ), float( pbr.baseColorFactor[ 1 ] ), float( pbr.baseColorFactor[ 2 ] ) };
					if ( pbr.baseColorTexture.index >= 0 && pbr.baseColorTexture.index < int( texIds.size() ) ) texId = texIds[ pbr.baseColorTexture.index ] & 0xFFFFu;
					if ( mat.extensions.count( "KHR_materials_diffuse_transmission" ) )
						gTag = 3903u;
					else if ( mat.extensions.count( "KHR_materials_transmission" ) )
						gTag = 3904u;
					else if ( mat.alphaMode == "MASK" )
						gTag = 3901u;
					else if ( mat.alphaMode == "BLEND" )
						gTag = 3902u;
				}
				auto readUV = [ & ]( size_t idx ) -> glm::vec2 {
					if ( !uvBase ) return { 0.0f, 0.0f };
					const uint8_t* p = uvBase + idx * uvStride;
					if ( uvComp == TINYGLTF_COMPONENT_TYPE_FLOAT ) return *reinterpret_cast< const glm::vec2* >( p );
					if ( uvComp == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT ) return { float( reinterpret_cast< const uint16_t* >( p )[ 0 ] ) / 65535.0f, float( reinterpret_cast< const uint16_t* >( p )[ 1 ] ) / 65535.0f };
					return { float( p[ 0 ] ) / 255.0f, float( p[ 1 ] ) / 255.0f };
				};
				auto emitTri = [ & ]( uint32_t i0, uint32_t i1, uint32_t i2 ) {
					glm::vec3 v0 = *reinterpret_cast< const glm::vec3* >( posBase + i0 * posStride );
					glm::vec3 v1 = *reinterpret_cast< const glm::vec3* >( posBase + i1 * posStride );
					glm::vec3 v2 = *reinterpret_cast< const glm::vec3* >( posBase + i2 * posStride );
					mMin = glm::min( mMin, glm::min( glm::min( v0, v1 ), v2 ) );
					mMax = glm::max( mMax, glm::max( glm::max( v0, v1 ), v2 ) );
					auto readCol = [ & ]( size_t idx ) -> glm::vec3 {
						if ( !colBase ) return glm::vec3( 1.0f );
						const uint8_t* ptr = colBase + idx * colStride;
						if ( colComp == TINYGLTF_COMPONENT_TYPE_FLOAT ) return *reinterpret_cast< const glm::vec3* >( ptr );
						if ( colComp == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT ) {
							const uint16_t* u = reinterpret_cast< const uint16_t* >( ptr );
							return glm::vec3( u[ 0 ], u[ 1 ], u[ 2 ] ) / 65535.0f;
						}
						return glm::vec3( ptr[ 0 ], ptr[ 1 ], ptr[ 2 ] ) / 255.0f;
					};
					glm::vec3 triTint = tint * ( ( readCol( i0 ) + readCol( i1 ) + readCol( i2 ) ) / 3.0f );
					meshPrims.push_back( bvhPrimitive_t::makeTriangle( v0, v1, v2, readUV( i0 ), readUV( i1 ), readUV( i2 ), triTint, gTag, texId ) );
				};
				if ( prim.indices >= 0 ) {
					const auto& idxAcc = model.accessors[ prim.indices ];
					const auto& idxView = model.bufferViews[ idxAcc.bufferView ];
					const uint8_t* idxBase = model.buffers[ idxView.buffer ].data.data() + idxView.byteOffset + idxAcc.byteOffset;
					for ( size_t k = 0; k + 2 < idxAcc.count; k += 3 ) {
						auto getI = [ & ]( size_t j ) -> uint32_t {
							if ( idxAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT ) return reinterpret_cast< const uint32_t* >( idxBase )[ j ];
							if ( idxAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT ) return reinterpret_cast< const uint16_t* >( idxBase )[ j ];
							return idxBase[ j ];
						};
						emitTri( getI( k ), getI( k + 1 ), getI( k + 2 ) );
					}
				} else {
					for ( size_t k = 0; k + 2 < posAcc.count; k += 3 )
						emitTri( uint32_t( k ), uint32_t( k + 1 ), uint32_t( k + 2 ) );
				}
			}
			if ( meshPrims.empty() ) continue;
			aabbBuf.resize( meshPrims.size() * 2 );
			for ( size_t i = 0; i < meshPrims.size(); ++i )
				meshPrims[ i ].computeAABB( aabbBuf[ i * 2 ], aabbBuf[ i * 2 + 1 ] );
			tinybvh::BVH bvh;
			bvh.BuildAABB( aabbBuf.data(), uint32_t( meshPrims.size() ) );
			meshBlas[ m ] = { uint32_t( blasNodes.size() ), uint32_t( blasPrims.size() ), mMin, mMax, true };
			blasNodes.insert( blasNodes.end(), bvh.bvhNode, bvh.bvhNode + bvh.usedNodes );
			for ( uint32_t i = 0; i < uint32_t( meshPrims.size() ); ++i )
				blasPrims.push_back( meshPrims[ bvh.primIdx[ i ] ] );
		}
		std::vector< glm::mat4 > instXfs;
		std::vector< int > instMesh;
		glm::vec3 sMin( 1e30f ), sMax( -1e30f );
		auto pushInst = [ & ]( int mIdx, const glm::mat4& xf ) {
			if ( mIdx < 0 || mIdx >= int( meshBlas.size() ) || !meshBlas[ mIdx ].valid ) return;
			instXfs.push_back( xf );
			instMesh.push_back( mIdx );
			const auto& mb = meshBlas[ mIdx ];
			for ( int c = 0; c < 8; ++c ) {
				glm::vec3 corner{ ( c & 1 ) ? mb.bMax.x : mb.bMin.x, ( c & 2 ) ? mb.bMax.y : mb.bMin.y, ( c & 4 ) ? mb.bMax.z : mb.bMin.z };
				glm::vec3 wc = glm::vec3( xf * glm::vec4( corner, 1.0f ) );
				sMin = glm::min( sMin, wc );
				sMax = glm::max( sMax, wc );
			}
		};
		auto visitNode = [ & ]( auto& self, int nIdx, const glm::mat4& pXf ) -> void {
			const auto& node = model.nodes[ nIdx ];
			glm::mat4 xf = pXf * nodeLocalMatrix( node );
			if ( auto extIt = node.extensions.find( "EXT_mesh_gpu_instancing" ); extIt != node.extensions.end() && extIt->second.Has( "attributes" ) ) {
				const auto& attrs = extIt->second.Get( "attributes" );
				int tAcc = attrs.Has( "TRANSLATION" ) ? attrs.Get( "TRANSLATION" ).GetNumberAsInt() : -1;
				int rAcc = attrs.Has( "ROTATION" ) ? attrs.Get( "ROTATION" ).GetNumberAsInt() : -1;
				int sAcc = attrs.Has( "SCALE" ) ? attrs.Get( "SCALE" ).GetNumberAsInt() : -1;
				size_t cnt = ( tAcc >= 0 ) ? model.accessors[ tAcc ].count : ( rAcc >= 0 ? model.accessors[ rAcc ].count : ( sAcc >= 0 ? model.accessors[ sAcc ].count : 0 ) );
				auto readV3 = [ & ]( int ai, size_t k, glm::vec3 def ) -> glm::vec3 {
					if ( ai < 0 ) return def;
					const auto& ac = model.accessors[ ai ];
					const auto& bv = model.bufferViews[ ac.bufferView ];
					return *reinterpret_cast< const glm::vec3* >( model.buffers[ bv.buffer ].data.data() + bv.byteOffset + ac.byteOffset + k * ( ac.ByteStride( bv ) ? ac.ByteStride( bv ) : 12 ) );
				};
				auto readQ = [ & ]( int ai, size_t k ) -> glm::quat {
					if ( ai < 0 ) return glm::quat( 1.0f, 0.0f, 0.0f, 0.0f );
					const auto& ac = model.accessors[ ai ];
					const auto& bv = model.bufferViews[ ac.bufferView ];
					const float* f = reinterpret_cast< const float* >( model.buffers[ bv.buffer ].data.data() + bv.byteOffset + ac.byteOffset + k * ( ac.ByteStride( bv ) ? ac.ByteStride( bv ) : 16 ) );
					return glm::quat( f[ 3 ], f[ 0 ], f[ 1 ], f[ 2 ] );
				};
				for ( size_t k = 0; k < cnt; ++k ) {
					glm::mat4 mInst = glm::translate( glm::mat4( 1.0f ), readV3( tAcc, k, glm::vec3( 0.0f ) ) ) * glm::mat4_cast( readQ( rAcc, k ) ) * glm::scale( glm::mat4( 1.0f ), readV3( sAcc, k, glm::vec3( 1.0f ) ) );
					pushInst( node.mesh, xf * mInst );
				}
			} else if ( node.mesh >= 0 ) {
				pushInst( node.mesh, xf );
			}
			for ( int ch : node.children )
				self( self, ch, xf );
		};
		int scIdx = model.defaultScene >= 0 ? model.defaultScene : 0;
		if ( scIdx < int( model.scenes.size() ) )
			for ( int r : model.scenes[ scIdx ].nodes )
				visitNode( visitNode, r, glm::mat4( 1.0f ) );
		glm::vec3 ext = glm::max( glm::vec3( 1e-3f ), sMax - sMin );
		float normScale = 900.0f / std::max( { ext.x, ext.y, ext.z } );
		glm::mat4 worldNorm = glm::translate( glm::mat4( 1.0f ), glm::vec3( 0.0f, -190.0f, 25.0f ) ) * glm::scale( glm::mat4( 1.0f ), glm::vec3( normScale ) ) * glm::translate( glm::mat4( 1.0f ), -glm::vec3( 0.5f * ( sMin.x + sMax.x ), sMin.y, 0.5f * ( sMin.z + sMax.z ) ) );
		std::vector< tinybvh::bvhvec4 > tlasAabbs( instXfs.size() * 2 );
		std::vector< bvhGpuInstance_t > rawInsts( instXfs.size() );
		for ( size_t i = 0; i < instXfs.size(); ++i ) {
			glm::mat4 mW = worldNorm * instXfs[ i ];
			const auto& mb = meshBlas[ instMesh[ i ] ];
			glm::vec3 iMin( 1e30f ), iMax( -1e30f );
			for ( int c = 0; c < 8; ++c ) {
				glm::vec3 wp = glm::vec3( mW * glm::vec4( ( c & 1 ) ? mb.bMax.x : mb.bMin.x, ( c & 2 ) ? mb.bMax.y : mb.bMin.y, ( c & 4 ) ? mb.bMax.z : mb.bMin.z, 1.0f ) );
				iMin = glm::min( iMin, wp );
				iMax = glm::max( iMax, wp );
			}
			tlasAabbs[ i * 2 ] = { iMin.x, iMin.y, iMin.z, 0.0f };
			tlasAabbs[ i * 2 + 1 ] = { iMax.x, iMax.y, iMax.z, 0.0f };
			glm::mat3 nMat = glm::transpose( glm::inverse( glm::mat3( mW ) ) );
			rawInsts[ i ].invTransform = glm::inverse( mW );
			uint32_t nOff = mb.nodeOff, pOff = mb.primOff;
			std::memcpy( &rawInsts[ i ].normalMat0, &nMat[ 0 ], 12 );
			std::memcpy( &rawInsts[ i ].normalMat0.w, &nOff, 4 );
			std::memcpy( &rawInsts[ i ].normalMat1, &nMat[ 1 ], 12 );
			std::memcpy( &rawInsts[ i ].normalMat1.w, &pOff, 4 );
			std::memcpy( &rawInsts[ i ].normalMat2, &nMat[ 2 ], 12 );
		}
		worldMin = glm::vec3( worldNorm * glm::vec4( sMin, 1.0f ) );
		worldMax = glm::vec3( worldNorm * glm::vec4( sMax, 1.0f ) );
		tinybvh::BVH tlas;
		tlas.BuildAABB( tlasAabbs.data(), uint32_t( rawInsts.size() ) );
		tlasNodes.assign( tlas.bvhNode, tlas.bvhNode + tlas.usedNodes );
		tlasInsts.resize( rawInsts.size() );
		for ( size_t i = 0; i < rawInsts.size(); ++i )
			tlasInsts[ i ] = rawInsts[ tlas.primIdx[ i ] ];
		VIOLET_LOG( "Loaded GLTF TLAS: {} instances, {} unique BLAS tris", tlasInsts.size(), blasPrims.size() );
		return !tlasInsts.empty();
	}
};
#endif