#include "creatures.h"
#include "engine.h"
#include "hydrology.h"
#include "mpmSoil.h"
#include "projectRegistry.h"
#include "trees.h"
#include "worldGen.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
namespace {

struct gpuVertex_t {
	glm::vec4 pos;
	glm::vec4 normal;
	glm::vec4 color;
};

struct cameraUBO_t {
	glm::mat4 viewProj;
	glm::mat4 lightViewProj;
	glm::vec4 sunDirAndTime;
};

struct ltreesApp_t : public engineBase_t {
	worldMaps_t world;
	hydrologySim_t hydro;
	mpmSoilSim_t mpmSoil;
	forestSystem_t forest;
	creatureSystem_t ecosystem;
	std::vector< meshVertex_t > terrainVerts;
	std::vector< meshVertex_t > staticFoliageVerts;
	std::vector< meshVertex_t > dynamicVerts;
	std::vector< spherePoint_t > foamSpheres;

	allocatedImage_t shadowImage{};
	allocatedImage_t shadowColorDummy{};
	allocatedBuffer_t cameraBuf{};
	allocatedBuffer_t vertexBuf{};
	allocatedBuffer_t lineBuf{};
	uint32_t vertexCapacity = 0;
	uint32_t vertexCount	= 0;
	uint32_t lineCapacity	= 0;
	uint32_t lineVertCount	= 0;

	glm::vec3 camTarget{ 0.0f, 0.06f, 0.0f };
	float camYaw	     = 0.72f;
	float camPitch	     = 0.64f;
	float camDist	     = 1.38f;
	bool prevHideGround  = false;
	bool terrainDirty    = false;
	bool terrainGpuDirty = true;
	bool foliageGpuDirty = true;
	uint32_t activeSeed  = 424242u;
	uint32_t rebuildTick = 0;
	float timeOfDay	     = 9.5f;
	float simTime	     = 0.0f;

	glm::vec3 getSunDir() {
		float sunAng = std::clamp( terminal.cvars[ "r_sunAngle" ].data.x, 0.25f, 1.50f );
		return glm::normalize( glm::vec3( std::cos( sunAng ) * 0.78f, std::sin( sunAng ), std::cos( sunAng ) * 0.62f ) );
	}

	glm::mat4 getViewProj( glm::vec3& outEye ) const {
		float aspect = ( drawExtent.height > 0 ) ? float( drawExtent.width ) / float( drawExtent.height ) : 16.0f / 9.0f;
		outEye =
		    camTarget +
		    glm::vec3( std::sin( camYaw ) * std::cos( camPitch ), std::sin( camPitch ), std::cos( camYaw ) * std::cos( camPitch ) ) * camDist;
		glm::mat4 view = glm::lookAt( outEye, camTarget, glm::vec3( 0.0f, 1.0f, 0.0f ) );
		glm::mat4 proj = glm::perspective( glm::radians( 46.0f ), aspect, 0.02f, 8.0f );
		proj[ 1 ][ 1 ] *= -1.0f;
		return proj * view;
	}

	void updateTerrainInPlace() {
		if ( terrainVerts.empty() ) return;
		const uint32_t step = 2, edgeC = worldMaps_t::DIM_XZ - step;
		size_t vi = 0;
		for ( uint32_t z = 0; z < edgeC; z += step ) {
			for ( uint32_t x = 0; x < edgeC; x += step ) {
				if ( vi + 5 >= terrainVerts.size() ) return;
				size_t i00 = world.idx( x, z ), i10 = world.idx( x + step, z ), i01 = world.idx( x, z + step ),
				       i11 = world.idx( x + step, z + step );
				float y00 = world.exactSurfY[ i00 ] / 256.0f, y10 = world.exactSurfY[ i10 ] / 256.0f,
				      y01 = world.exactSurfY[ i01 ] / 256.0f, y11 = world.exactSurfY[ i11 ] / 256.0f;
				glm::vec3 c00 =
				    world.surfColor[ i00 ] * world.cachedValleyAO[ ( ( z >> 2 ) << 2 ) * worldMaps_t::DIM_XZ + ( ( x >> 2 ) << 2 ) ];
				glm::vec3 c10 = world.surfColor[ i10 ] *
						world.cachedValleyAO[ ( ( z >> 2 ) << 2 ) * worldMaps_t::DIM_XZ + ( ( ( x + step ) >> 2 ) << 2 ) ];
				glm::vec3 c01 = world.surfColor[ i01 ] *
						world.cachedValleyAO[ ( ( ( z + step ) >> 2 ) << 2 ) * worldMaps_t::DIM_XZ + ( ( x >> 2 ) << 2 ) ];
				glm::vec3 c11 =
				    world.surfColor[ i11 ] *
				    world.cachedValleyAO[ ( ( ( z + step ) >> 2 ) << 2 ) * worldMaps_t::DIM_XZ + ( ( ( x + step ) >> 2 ) << 2 ) ];
				bool diag		     = std::abs( y00 - y11 ) <= std::abs( y10 - y01 );
				terrainVerts[ vi + 0 ].pos.y = y00;
				terrainVerts[ vi + 0 ].color = c00;
				terrainVerts[ vi + 1 ].pos.y = y01;
				terrainVerts[ vi + 1 ].color = c01;
				terrainVerts[ vi + 2 ].pos.y = diag ? y11 : y10;
				terrainVerts[ vi + 2 ].color = diag ? c11 : c10;
				terrainVerts[ vi + 3 ].pos.y = diag ? y00 : y10;
				terrainVerts[ vi + 3 ].color = diag ? c00 : c10;
				terrainVerts[ vi + 4 ].pos.y = diag ? y11 : y01;
				terrainVerts[ vi + 4 ].color = diag ? c11 : c01;
				terrainVerts[ vi + 5 ].pos.y = diag ? y10 : y11;
				terrainVerts[ vi + 5 ].color = diag ? c10 : c11;
				vi += 6;
			}
		}
	}

	void syncSceneMesh( bool rebuildTerrain ) {
		bool hideGround = terminal.cvars[ "r_hideGround" ].data.x != 0.0f;
		if ( rebuildTerrain ) {
			world.buildSceneMesh( hideGround, terrainVerts );
			terrainGpuDirty = foliageGpuDirty = true;
		} else if ( terrainDirty && !hideGround && ( rebuildTick % 4u == 0u ) ) {
			updateTerrainInPlace();
			terrainDirty	= false;
			terrainGpuDirty = true;
		}
		if ( foliageGpuDirty ) {
			staticFoliageVerts.clear();
			forest.buildWoodAndLeafMeshes( hideGround, 0.0f, staticFoliageVerts );
			glm::vec3 gcSun;
			float gcDay = 1.0f;
			evalCelestialLight( gcSun, gcDay );
			forest.buildGroundcoverMesh( hideGround, 0.0f, gcSun, staticFoliageVerts );
		}
		dynamicVerts.clear();
		forest.buildLitterAndFruitMesh( hideGround, dynamicVerts );
		mpmSoil.buildParticleMesh( hideGround, dynamicVerts );
		ecosystem.buildCreatureMesh( hideGround, dynamicVerts );
		uint32_t sx = hydro.springX * 4u + 2u, sz = hydro.springZ * 4u + 2u;
		forest.emitAyleidSpringRuin( { float( sx ) / float( worldMaps_t::DIM_XZ ) - 0.5f, world.exactSurfY[ world.idx( sx, sz ) ] / 256.0f,
					       float( sz ) / float( worldMaps_t::DIM_XZ ) - 0.5f },
					     simTime, dynamicVerts );

		vertexCount = uint32_t( terrainVerts.size() + staticFoliageVerts.size() + dynamicVerts.size() );
		if ( vertexCount == 0 ) return;
		if ( vertexCount > vertexCapacity || vertexBuf.buffer == VK_NULL_HANDLE ) {
			if ( vertexBuf.buffer != VK_NULL_HANDLE ) vkCtx.deferDestroyBuffer( vertexBuf );
			vertexCapacity	= std::max( 65536u, vertexCount * 2u );
			vertexBuf	= vkCtx.createBuffer( size_t( vertexCapacity ) * sizeof( gpuVertex_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
							      VMA_MEMORY_USAGE_CPU_TO_GPU, "LTrees_MeshVerts" );
			terrainGpuDirty = foliageGpuDirty = true;
		}
		auto* dst = reinterpret_cast< gpuVertex_t* >( vertexBuf.info.pMappedData );
		if ( terrainGpuDirty ) {
			for ( size_t i = 0; i < terrainVerts.size(); ++i )
				dst[ i ] = { glm::vec4( terrainVerts[ i ].pos, 1.0f ), glm::vec4( terrainVerts[ i ].normal, 0.0f ),
					     glm::vec4( terrainVerts[ i ].color, 1.0f ) };
			terrainGpuDirty = false;
		}
		size_t fOff = terrainVerts.size();
		if ( foliageGpuDirty ) {
			for ( size_t i = 0; i < staticFoliageVerts.size(); ++i )
				dst[ fOff + i ] = {
				    glm::vec4( staticFoliageVerts[ i ].pos, 1.0f ),
				    glm::vec4( staticFoliageVerts[ i ].normal, std::max( 0.0005f, staticFoliageVerts[ i ].windWeight ) ),
				    glm::vec4( staticFoliageVerts[ i ].color, 1.0f ) };
			foliageGpuDirty = false;
		}
		size_t dOff = fOff + staticFoliageVerts.size();
		for ( size_t i = 0; i < dynamicVerts.size(); ++i ) {
			const auto& v	= dynamicVerts[ i ];
			dst[ dOff + i ] = { glm::vec4( v.pos, 1.0f ),
					    glm::vec4( v.normal, ( v.normal.y < -0.999f && v.color.r > 0.35f && v.color.g < 0.28f ) ? -1.0f : 0.0f ),
					    glm::vec4( v.color, 1.0f ) };
		}
		if ( auto* pipe = pipelines.get( "LTrees_Mesh" ); pipe && pipe->descriptors.size() >= 2 )
			pipe->descriptors[ 1 ].size = size_t( vertexCount ) * sizeof( gpuVertex_t );
		if ( auto* spipe = pipelines.get( "LTrees_Shadow" ); spipe && spipe->descriptors.size() >= 2 )
			spipe->descriptors[ 1 ].size = size_t( vertexCount ) * sizeof( gpuVertex_t );
	}

	void regenerateWorld( uint32_t newSeed ) {
		activeSeed			  = newSeed;
		terminal.cvars[ "r_seed" ].data.x = float( activeSeed );
		world.generate( activeSeed );
		hydro.init( world );
		mpmSoil.init();
		forest.seedForest( world, activeSeed, 42u );
		ecosystem.init( world, hydro.depth, hydro.GRID_W, forest, activeSeed );
		syncSceneMesh( true );
		VIOLET_LOG( "Generated seed {} | {} trees, {} clumps, {} creatures, {} tubers", activeSeed, forest.trees.size(), forest.clumps.size(),
			    ecosystem.creatures.size(), ecosystem.tubers.size() );
	}

	void onInit() override {
		terminal.bindCvarInt( "r_seed", int( activeSeed ), "World generation PRNG seed",
				      [ this ]( int s ) { regenerateWorld( uint32_t( std::max( 1, s ) ) ); } );
		terminal.addCvar( "r_hideGround", cvarType_e::BOOL, "Cutaway ground to inspect buried rocks, roots, tubers & aquifers" );
		terminal.cvars[ "r_hideGround" ].data.x = 0.0f;
		terminal.addCvar( "r_sunAngle", cvarType_e::FLOAT, "Sun elevation angle in radians (0.1 - 1.5)" );
		terminal.cvars[ "r_sunAngle" ].data.x = 0.96f;
		terminal.addCvar( "r_aoStrength", cvarType_e::FLOAT, "Screen-space ambient occlusion strength (0.0 - 2.0)" );
		terminal.cvars[ "r_aoStrength" ].data.x = 2.05f;
		terminal.addCvar( "r_giStrength", cvarType_e::FLOAT, "Screen-space bounce GI color bleeding strength (0.0 - 2.0)" );
		terminal.cvars[ "r_giStrength" ].data.x = 0.85f;
		terminal.addCvar( "sim_active", cvarType_e::BOOL, "Run or pause simulation" );
		terminal.cvars[ "sim_active" ].data.x = 1.0f;
		terminal.addCvar( "sim_rainRate", cvarType_e::FLOAT, "Ambient rainfall & cutbank slump rate" );
		terminal.cvars[ "sim_rainRate" ].data.x = 0.02f;
		terminal.addCvar( "sim_erosionScale", cvarType_e::FLOAT, "Hydraulic erosion multiplier" );
		terminal.cvars[ "sim_erosionScale" ].data.x = 1.0f;
		terminal.addCvar( "sim_growthSpeed", cvarType_e::FLOAT, "Forest & creature simulation speed multiplier" );
		terminal.cvars[ "sim_growthSpeed" ].data.x = 1.0f;
		terminal.addCvar( "r_renderScale", cvarType_e::FLOAT, "Internal render resolution scale (0.25 - 1.0)" );
		terminal.cvars[ "r_renderScale" ].data.x = 1.0f;
		renderScale				 = 1.0f;
		terminal.cvars[ "r_width" ].data.x	 = 1057.0f;
		terminal.cvars[ "r_height" ].data.x	 = 689.0f;
		if ( window.handle ) SDL_SetWindowSize( window.handle, 1057, 689 );
		shadowColorDummy =
		    vkCtx.createImage( { 2048, 2048, 1 }, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, "LTrees_ShadowDummy" );
		shadowImage = vkCtx.createImage( { 2048, 2048, 1 }, VK_FORMAT_D32_SFLOAT,
						 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, "LTrees_ShadowMap" );
		cameraBuf =
		    vkCtx.createBuffer( sizeof( cameraUBO_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "LTrees_CameraUBO" );
		lineBuf	     = vkCtx.createBuffer( 4096 * sizeof( lineVert_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU,
						   "LTrees_Lines3D" );
		lineCapacity = 4096u;

		world.generate( activeSeed );
		hydro.init( world );
		mpmSoil.init();
		forest.seedForest( world, activeSeed, 42u );
		ecosystem.init( world, hydro.depth, hydro.GRID_W, forest, activeSeed );
		syncSceneMesh( true );

		rasterConfig_t shadCfg{};
		shadCfg.name		    = "LTrees_Shadow";
		shadCfg.shaderPathVert	    = PROJECT_ROOT_DIR "/projects/LTrees/shaders/shadow.vert";
		shadCfg.shaderPathFrag	    = PROJECT_ROOT_DIR "/projects/LTrees/shaders/shadow.frag";
		shadCfg.drawImage	    = &shadowColorDummy;
		shadCfg.depthImage	    = &shadowImage;
		shadCfg.clearDepth	    = true;
		shadCfg.depthTest	    = true;
		shadCfg.depthWrite	    = true;
		shadCfg.getRenderResolution = []() { return VkExtent2D{ 2048u, 2048u }; };
		shadCfg.descriptors	    = {
		    { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( cameraBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, size_t( vertexCount ) * sizeof( gpuVertex_t ), 0,
			      [ this ]() { return resource_t( vertexBuf.buffer ); } } };
		shadCfg.dispatch = [ this ]( VkCommandBuffer cmd ) {
			if ( vertexCount > 0 ) vkCmdDraw( cmd, vertexCount, 1, 0, 0 );
		};
		pipelines.add( shadCfg );

		rasterConfig_t cfg{};
		cfg.name	   = "LTrees_Mesh";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LTrees/shaders/mesh.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LTrees/shaders/mesh.frag";
		cfg.drawImage	   = &drawImage;
		cfg.depthImage	   = &depthImage;
		cfg.clearColor	   = true;
		glm::vec3 sunNow;
		float dayNow = 1.0f;
		evalCelestialLight( sunNow, dayNow );
		cfg.clearColorValue	= glm::vec4( 0.0f, 0.0f, 0.0f, 1.0f );
		cfg.clearDepth		= true;
		cfg.depthTest		= true;
		cfg.depthWrite		= true;
		cfg.blendMode		= blendMode_t::NONE;
		cfg.getRenderResolution = [ this ]() { return drawExtent; };
		cfg.descriptors		= {
		    { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( cameraBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, size_t( vertexCount ) * sizeof( gpuVertex_t ), 0,
			      [ this ]() { return resource_t( vertexBuf.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, bindless.samplers[ bindless::SAMPLER_LINEAR_CLAMP ],
			      [ this ]() { return resource_t( &shadowImage ); }, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
		cfg.dispatch = [ this ]( VkCommandBuffer cmd ) {
			if ( vertexCount > 0 ) vkCmdDraw( cmd, vertexCount, 1, 0, 0 );
		};
		pipelines.add( cfg );

		rasterConfig_t lineCfg{};
		lineCfg.name		    = "LTrees_Lines";
		lineCfg.shaderPathVert	    = PROJECT_ROOT_DIR "/projects/LTrees/shaders/lines.vert";
		lineCfg.shaderPathFrag	    = PROJECT_ROOT_DIR "/projects/LTrees/shaders/lines.frag";
		lineCfg.drawImage	    = &drawImage;
		lineCfg.depthImage	    = &depthImage;
		lineCfg.topology	    = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
		lineCfg.clearColor	    = false;
		lineCfg.clearDepth	    = false;
		lineCfg.depthTest	    = true;
		lineCfg.depthWrite	    = false;
		lineCfg.blendMode	    = blendMode_t::ALPHA;
		lineCfg.getRenderResolution = [ this ]() { return drawExtent; };
		lineCfg.descriptors	    = {
		    { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( cameraUBO_t ), 0, [ this ]() { return resource_t( cameraBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, sizeof( lineVert_t ) * 2, 0, [ this ]() { return resource_t( lineBuf.buffer ); } } };
		lineCfg.dispatch = [ this ]( VkCommandBuffer cmd ) {
			if ( lineVertCount >= 2 ) vkCmdDraw( cmd, lineVertCount, 1, 0, 0 );
		};
		pipelines.add( lineCfg );

		computeConfig_t ssaoCfg{};
		ssaoCfg.name	    = "LTrees_SSAO_GI";
		ssaoCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/LTrees/shaders/ssao_gi.comp";
		ssaoCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, [ this ]() { return resource_t( &drawImage ); }, VK_IMAGE_LAYOUT_GENERAL },
		    { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, bindless.samplers[ bindless::SAMPLER_NEAREST_CLAMP ],
		      [ this ]() { return resource_t( &depthImage ); }, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
		ssaoCfg.dispatch = [ this ]( VkCommandBuffer cmd ) {
			if ( drawExtent.width > 0 && drawExtent.height > 0 )
				vkCmdDispatch( cmd, ( drawExtent.width + 15u ) / 16u, ( drawExtent.height + 15u ) / 16u, 1u );
		};
		pipelines.add( ssaoCfg );
		if ( auto* sp = pipelines.get( "Core_SphereRenderer" ) ) sp->rasterCfg.getRenderResolution = [ this ]() { return drawExtent; };

		VIOLET_LOG( "LTrees Ready | {} trees, {} grass clumps, {} creatures, {} tubers", forest.trees.size(), forest.clumps.size(),
			    ecosystem.creatures.size(), ecosystem.tubers.size() );
	}
	void evalCelestialLight( glm::vec3& outDir, float& outDayMix ) {
		bool isDay  = ( timeOfDay >= 6.0f && timeOfDay < 18.0f );
		float phase = isDay ? ( ( timeOfDay - 6.0f ) / 12.0f ) : ( std::fmod( timeOfDay + 6.0f, 12.0f ) / 12.0f );
		float arc   = phase * 3.14159265f;
		float maxEl = std::clamp( terminal.cvars[ "r_sunAngle" ].data.x, 0.45f, 1.35f );
		float elev  = std::sin( arc ) * maxEl;
		float azim  = -std::cos( arc ) * 1.15f + ( isDay ? 0.55f : 0.85f );
		outDir	    = glm::normalize(
			 glm::vec3( std::cos( azim ) * std::cos( elev ), std::max( 0.24f, std::sin( elev ) ), std::sin( azim ) * std::cos( elev ) ) );
		float twi = glm::smoothstep( 0.0f, 0.14f, phase ) * glm::smoothstep( 1.0f, 0.86f, phase );
		outDayMix = isDay ? ( 0.45f + 0.55f * twi ) : ( 0.42f * ( 1.0f - twi ) + 0.18f );
	}

	void onUpdate( float dt ) override {
		PROFILE_SCOPE( "ltreesApp_t::onUpdate" );
		float baseScale = std::clamp( terminal.cvars[ "r_renderScale" ].data.x, 0.25f, 1.0f );
		double winPx	= double( vkCtx.swapchainExtent.width ) * double( vkCtx.swapchainExtent.height );
		double refPx	= 1057.0 * 689.0;
		float autoCap	= ( winPx > refPx + 1000.0 ) ? float( std::sqrt( refPx / winPx ) ) : 1.0f;
		renderScale	= std::clamp( baseScale * autoCap, 0.20f, 1.0f );
		if ( terminal.active || walrus.active ) return;
		float safeDt = std::min( dt, 0.05f );

		if ( input.getState4( KEY_SPACE ) == KEYSTATE_RISING ) {
			float& sa = terminal.cvars[ "sim_active" ].data.x;
			sa	  = ( sa == 0.0f ) ? 1.0f : 0.0f;
		}
		if ( input.getState4( KEY_G ) == KEYSTATE_RISING ) {
			float& hg = terminal.cvars[ "r_hideGround" ].data.x;
			hg	  = ( hg == 0.0f ) ? 1.0f : 0.0f;
		}
		bool hideGround = terminal.cvars[ "r_hideGround" ].data.x != 0.0f;
		if ( hideGround != prevHideGround ) {
			prevHideGround = hideGround;
			syncSceneMesh( true );
			terrainDirty = false;
		}
		if ( input.getState4( KEY_R ) == KEYSTATE_RISING ) regenerateWorld( genSeed() & 0x00FFFFFFu );

		int lmb	   = input.getState4( MOUSE_BUTTON_LEFT );
		int rmb	   = input.getState4( MOUSE_BUTTON_RIGHT );
		int mmb	   = input.getState4( MOUSE_BUTTON_MIDDLE );
		bool pour  = ( lmb == KEYSTATE_ON || lmb == KEYSTATE_RISING || mmb == KEYSTATE_ON || mmb == KEYSTATE_RISING );
		bool orbit = ( rmb == KEYSTATE_ON );
		if ( orbit ) {
			vec2 delta = input.getMouseDelta();
			camYaw -= delta.x * 0.0065f;
			camPitch = std::clamp( camPitch + delta.y * 0.0065f, 0.08f, 1.48f );
		}
		vec2 wheel = input.getMouseWheel();
		if ( wheel.y != 0.0f ) camDist = std::clamp( camDist * ( wheel.y > 0.0f ? 0.90f : 1.11f ), 0.16f, 2.50f );

		float moveSpd = ( input.ctrlHeld() ? 0.12f : 0.55f ) * safeDt;
		glm::vec3 fwd( -std::sin( camYaw ), 0.0f, -std::cos( camYaw ) );
		glm::vec3 right( std::cos( camYaw ), 0.0f, -std::sin( camYaw ) );
		if ( input.getState( KEY_W ) ) camTarget += fwd * moveSpd;
		if ( input.getState( KEY_S ) ) camTarget -= fwd * moveSpd;
		if ( input.getState( KEY_D ) ) camTarget += right * moveSpd;
		if ( input.getState( KEY_A ) ) camTarget -= right * moveSpd;
		if ( input.getState( KEY_E ) ) camTarget.y += moveSpd;
		if ( input.getState( KEY_Q ) ) camTarget.y -= moveSpd;
		camTarget = glm::clamp( camTarget, glm::vec3( -0.48f, 0.0f, -0.48f ), glm::vec3( 0.48f, 0.45f, 0.48f ) );

		glm::vec3 eye( 0.0f );
		glm::mat4 vp = getViewProj( eye );

		if ( pour && drawExtent.width > 0 && drawExtent.height > 0 ) {
			vec2 nmp      = input.getNormalizedMousePos();
			float ndcX    = nmp.x * 2.0f - 1.0f;
			float ndcY    = nmp.y * 2.0f - 1.0f;
			glm::mat4 inv = glm::inverse( vp );
			glm::vec4 pN  = inv * glm::vec4( ndcX, ndcY, 0.0f, 1.0f );
			glm::vec4 pF  = inv * glm::vec4( ndcX, ndcY, 1.0f, 1.0f );
			glm::vec3 rd  = glm::normalize( glm::vec3( pF ) / pF.w - glm::vec3( pN ) / pN.w );

			for ( float t = 0.05f; t < 2.8f; t += 0.003f ) {
				glm::vec3 wp = eye + rd * t;
				if ( std::abs( wp.x ) >= 0.495f || std::abs( wp.z ) >= 0.495f || wp.y < 0.0f || wp.y > 0.5f ) continue;
				uint32_t gx = uint32_t(
				    std::clamp( int( ( wp.x + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
				uint32_t gz = uint32_t(
				    std::clamp( int( ( wp.z + 0.5f ) * float( worldMaps_t::DIM_XZ ) ), 0, int( worldMaps_t::DIM_XZ ) - 1 ) );
				float sy = world.exactSurfY[ world.idx( gx, gz ) ];
				if ( wp.y * 256.0f <= sy ) {
					hydro.pourAtWorldPos( world, wp, safeDt );
					mpmSoil.spawnSplash( wp, sy, uint32_t( vkCtx.frameNumber ) );
					break;
				}
			}
		}

		bool simActive = terminal.cvars[ "sim_active" ].data.x != 0.0f;
		if ( simActive ) {
			simTime += safeDt;
			timeOfDay	   = std::fmod( timeOfDay + safeDt * 0.25f, 24.0f );
			float rainRate	   = terminal.cvars[ "sim_rainRate" ].data.x;
			float erosionScale = terminal.cvars[ "sim_erosionScale" ].data.x;
			float growthSpeed  = terminal.cvars[ "sim_growthSpeed" ].data.x;
			uint32_t fSeed	   = uint32_t( vkCtx.frameNumber );

			{
				PROFILE_SCOPE( "hydro.step" );
				if ( hydro.step( world, safeDt, rainRate, erosionScale ) ) terrainDirty = true;
			}
			{
				PROFILE_SCOPE( "mpmSoil.step" );
				if ( mpmSoil.step( world, safeDt, rainRate, fSeed ) ) terrainDirty = true;
			}
			{
				PROFILE_SCOPE( "forest.stepEcosystem" );
				if ( forest.stepEcosystem( world, safeDt, growthSpeed, fSeed, &terrainDirty ) ) foliageGpuDirty = true;
			}
			{
				PROFILE_SCOPE( "ecosystem.stepCreatures" );
				ecosystem.stepCreatures( world, hydro.depth, hydro.GRID_W, forest, safeDt, growthSpeed, fSeed );
			}
		}
		float drawAspect = ( drawExtent.height > 0 ) ? float( drawExtent.width ) / float( drawExtent.height ) : 16.0f / 9.0f;
		hydro.emitFoamSpheres( world, vp, eye, drawAspect, safeDt, simActive, foamSpheres );
		spheres.upload( foamSpheres );

		++rebuildTick;
		syncSceneMesh( false );

		glm::vec3 sunDir;
		float dayMix = 1.0f;
		evalCelestialLight( sunDir, dayMix );
		glm::vec3 lUp	= ( std::abs( sunDir.y ) > 0.92f ) ? glm::vec3( 0.0f, 0.0f, -1.0f ) : glm::vec3( 0.0f, 1.0f, 0.0f );
		glm::mat4 lView = glm::lookAt( glm::vec3( 0.0f, 0.08f, 0.0f ) + sunDir * 1.35f, glm::vec3( 0.0f, 0.08f, 0.0f ), lUp );
		glm::mat4 lProj = glm::orthoZO( -0.68f, 0.68f, -0.68f, 0.68f, 0.1f, 3.0f );
		lProj[ 1 ][ 1 ] *= -1.0f;

		cameraUBO_t ubo{};
		ubo.viewProj	  = vp;
		ubo.lightViewProj = lProj * lView;
		ubo.sunDirAndTime = glm::vec4( sunDir, dayMix );
		std::memcpy( cameraBuf.info.pMappedData, &ubo, sizeof( cameraUBO_t ) );
	}

	void onRecord( VkCommandBuffer cmd ) override {
		PROFILE_SCOPE( "ltreesApp_t::onRecord" );
		uint32_t seed  = genSeed();
		uint32_t frame = uint32_t( vkCtx.frameNumber );

		if ( auto* spipe = pipelines.get( "LTrees_Shadow" ) )
			spipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, seed, frame );
		if ( auto* pipe = pipelines.get( "LTrees_Mesh" ) ) pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, seed, frame );
		spheres.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, seed, frame );
		if ( auto* ssao = pipelines.get( "LTrees_SSAO_GI" ) ) {
			float aoStr		   = std::clamp( terminal.cvars[ "r_aoStrength" ].data.x, 0.0f, 2.0f );
			float giStr		   = std::clamp( terminal.cvars[ "r_giStrength" ].data.x, 0.0f, 2.0f );
			uint32_t aoU16		   = uint32_t( std::clamp( aoStr, 0.0f, 2.0f ) * 1000.0f );
			uint32_t giU16		   = uint32_t( std::clamp( giStr, 0.0f, 2.0f ) * 1000.0f );
			ssao->pushConstants.param0 = ( drawExtent.width & 0xFFFFu ) | ( ( drawExtent.height & 0xFFFFu ) << 16u );
			ssao->pushConstants.param1 = ( aoU16 & 0xFFFFu ) | ( ( giU16 & 0xFFFFu ) << 16u );
			ssao->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, seed, frame );
		}
	}

	void onShutdown() override {
		vkDeviceWaitIdle( vkCtx.device );
		vkCtx.destroyImage( shadowColorDummy );
		vkCtx.destroyImage( shadowImage );
		vkCtx.destroyBuffer( cameraBuf );
		vkCtx.destroyBuffer( vertexBuf );
		vkCtx.destroyBuffer( lineBuf );
		shadowImage = {};
		cameraBuf   = {};
		vertexBuf   = {};
		lineBuf	    = {};
	}
};

} // namespace
VIOLET_REGISTER_PROJECT( "LTrees", "L-System Trees, Hydrology & MPM Soil Simulation", "folderIcon.png", ltreesApp_t, "projects/LTrees/main.cpp",
			 "projects/LTrees/trees.h", "projects/LTrees/hydrology.h", "projects/LTrees/mpmSoil.h", "projects/LTrees/creatures.h",
			 "projects/LTrees/worldGen.h", "projects/LTrees/shaders/mesh.vert", "projects/LTrees/shaders/mesh.frag" );