// =============================================================================
// pipelineManager.h - Declarative Compute & Graphics Pipeline Manager
// =============================================================================
#ifndef PIPELINEMANAGER_H
#define PIPELINEMANAGER_H

#include "shaderCompiler.h"
#include "vkDescriptors.h"
#include "vkPipelineBuilder.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

struct pushConstants_t {
	uint32_t wangSeed = 0;
	uint32_t frame	  = 0;
	uint32_t param0	  = 0;
	uint32_t param1	  = 0;
};

struct resource_t {
	enum class type_t { NONE, IMAGE_VIEW, BUFFER };
	type_t type = type_t::NONE;
	union {
		VkImageView imageView;
		VkBuffer buffer;
	};
	resource_t() : type( type_t::NONE ), buffer( VK_NULL_HANDLE ) {}
	resource_t( VkBuffer b ) : type( type_t::BUFFER ), buffer( b ) {}
	resource_t( VkImageView v ) : type( type_t::IMAGE_VIEW ), imageView( v ) {}
	allocatedImage_t* image = nullptr;
	resource_t( allocatedImage_t* img, uint32_t mip = 0 )
	    : type( img ? type_t::IMAGE_VIEW : type_t::NONE ), image( img ), imageView( img ? img->imageView[ mip ] : VK_NULL_HANDLE ) {}
};

struct descriptorItem_t {
	uint32_t index	      = 0;
	VkDescriptorType type = VK_DESCRIPTOR_TYPE_MAX_ENUM;
	std::function< resource_t() > get;
	VkSampler sampler    = VK_NULL_HANDLE;
	VkImageLayout layout = VK_IMAGE_LAYOUT_GENERAL;
	size_t size	     = 0;
	size_t offset	     = 0;

	descriptorItem_t( uint32_t idx, VkDescriptorType t, VkSampler samp, std::function< resource_t() > fn,
			  VkImageLayout lay = VK_IMAGE_LAYOUT_GENERAL )
	    : index( idx ), type( t ), get( std::move( fn ) ), sampler( samp ), layout( lay ) {}

	descriptorItem_t( uint32_t idx, VkDescriptorType t, size_t sz, size_t off, std::function< resource_t() > fn )
	    : index( idx ), type( t ), get( std::move( fn ) ), size( sz ), offset( off ) {}

	void transitionIfNeeded( VkCommandBuffer cmd ) const {
		auto r = get();
		if ( r.image ) vk::syncImage( cmd, *r.image, layout, r.image->format == VK_FORMAT_D32_SFLOAT );
	}
	void write( descriptorWriter_t& writer ) const {
		resource_t res = get();
		if ( res.type == resource_t::type_t::NONE ) return;
		if ( type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE || type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ) {
			writer.writeImage( index, res.imageView, sampler, layout, type );
		} else {
			writer.writeBuffer( index, res.buffer, size, offset, type );
		}
	}
};

enum class pipelineType_t { NONE, COMPUTE, GRAPHICS };

struct computeConfig_t {
	std::string name;
	std::string shaderPath;
	std::vector< descriptorItem_t > descriptors;
	std::function< void( VkCommandBuffer ) > dispatch;
	std::function< void( VkCommandBuffer, struct pipeline_t& ) > updatePushConstants;
	std::vector< VkImageMemoryBarrier2 > imageBarriers;
	std::vector< std::pair< allocatedImage_t*, VkImageMemoryBarrier2 > > dynamicImageBarriers;
	std::vector< VkBufferMemoryBarrier2 > bufferBarriers;
	bool customDescriptorWrite = false;
};

struct rasterConfig_t {
	std::string name;
	std::string shaderPathVert;
	std::string shaderPathFrag;
	std::vector< descriptorItem_t > descriptors;
	std::function< void( VkCommandBuffer ) > dispatch;
	std::function< void( VkCommandBuffer, struct pipeline_t& ) > updatePushConstants;
	std::function< VkExtent2D() > getRenderResolution;
	std::vector< VkImageMemoryBarrier2 > imageBarriers;
	std::vector< std::pair< allocatedImage_t*, VkImageMemoryBarrier2 > > dynamicImageBarriers;
	std::vector< VkBufferMemoryBarrier2 > bufferBarriers;
	allocatedImage_t* drawImage  = nullptr;
	allocatedImage_t* pickImage  = nullptr;
	allocatedImage_t* depthImage = nullptr;
	VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkCompareOp depthOp	     = VK_COMPARE_OP_GREATER_OR_EQUAL;
	blendMode_t blendMode	     = blendMode_t::NONE;
	float minDepth		     = 0.0f;
	float maxDepth		     = 1.0f;
	glm::vec4 clearColorValue    = glm::vec4( 0.0f, 0.0f, 0.0f, 1.0f );
	bool clearColor		     = false;
	bool clearPick		     = false;
	bool clearDepth		     = false;
	bool depthTest		     = true;
	bool depthWrite		     = true;
	bool defaultEndRendering     = true;
};
struct pipeline_t {
	pipelineType_t type		= pipelineType_t::NONE;
	VkPipeline pipeline		= VK_NULL_HANDLE;
	VkPipelineLayout layout		= VK_NULL_HANDLE;
	VkDescriptorSetLayout dsl	= VK_NULL_HANDLE;
	VkDescriptorSetLayout globalDsl = VK_NULL_HANDLE;
	pushConstants_t pushConstants{};
	computeConfig_t computeCfg;
	rasterConfig_t rasterCfg;
	std::vector< descriptorItem_t > descriptors;
	std::vector< VkImageMemoryBarrier2 > imageBarriers;
	std::vector< std::pair< allocatedImage_t*, VkImageMemoryBarrier2 > > dynamicImageBarriers;
	std::vector< VkBufferMemoryBarrier2 > bufferBarriers;

	VkShaderStageFlags stageFlags() const {
		return ( type == pipelineType_t::COMPUTE ) ? VK_SHADER_STAGE_COMPUTE_BIT
							   : ( VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT );
	}

	void destroy( VkDevice device ) {
		if ( pipeline != VK_NULL_HANDLE ) vkDestroyPipeline( device, pipeline, nullptr );
		if ( layout != VK_NULL_HANDLE ) vkDestroyPipelineLayout( device, layout, nullptr );
		if ( dsl != VK_NULL_HANDLE ) vkDestroyDescriptorSetLayout( device, dsl, nullptr );
		pipeline = VK_NULL_HANDLE;
		layout	 = VK_NULL_HANDLE;
		dsl	 = VK_NULL_HANDLE;
	}

	bool initCompute( VkDevice device, const shaderCompiler_t& compiler, const computeConfig_t& cfg ) {
		PROFILE_SCOPE( fmt::format( "initCompute ({})", cfg.name ) );
		std::vector< uint32_t > spirv;
		{
			PROFILE_SCOPE( "compileToSpirv" );
			spirv = compiler.compileToSpirv( cfg.shaderPath, EShLangCompute );
		}
		VkShaderModule mod = VK_NULL_HANDLE;
		{
			PROFILE_SCOPE( "createShaderModule" );
			mod = createShaderModule( device, spirv );
		}
		if ( mod == VK_NULL_HANDLE ) return ( false );
		if ( dsl != VK_NULL_HANDLE ) vkDestroyDescriptorSetLayout( device, dsl, nullptr );
		if ( layout != VK_NULL_HANDLE ) vkDestroyPipelineLayout( device, layout, nullptr );
		type		     = pipelineType_t::COMPUTE;
		computeCfg	     = cfg;
		descriptors	     = cfg.descriptors;
		imageBarriers	     = cfg.imageBarriers;
		dynamicImageBarriers = cfg.dynamicImageBarriers;
		bufferBarriers	     = cfg.bufferBarriers;

		descriptorLayoutBuilder_t lb;
		for ( const auto& d : descriptors )
			lb.addBinding( d.index, d.type );
		dsl = lb.build( device, VK_SHADER_STAGE_COMPUTE_BIT );
		setDebugName( device, VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT, uint64_t( dsl ), ( cfg.name + "_DSL" ).c_str() );

		VkPushConstantRange pc		      = { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, 0,
							  sizeof( pushConstants_t ) };
		VkDescriptorSetLayout layouts[ 2 ]    = { globalDsl, dsl };
		uint32_t layoutCount		      = ( globalDsl != VK_NULL_HANDLE ) ? 2u : 1u;
		const VkDescriptorSetLayout* pLayouts = ( globalDsl != VK_NULL_HANDLE ) ? layouts : &dsl;
		VkPipelineLayoutCreateInfo li	      = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, layoutCount, pLayouts, 1, &pc };
		{
			PROFILE_SCOPE( "vkCreatePipelineLayout" );
			VK_CHECK( vkCreatePipelineLayout( device, &li, nullptr, &layout ) );
		}

		VkPipelineShaderStageCreateInfo stage = {
		    VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, mod, "main", nullptr };
		VkComputePipelineCreateInfo ci = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, nullptr, 0, stage, layout, VK_NULL_HANDLE, 0 };
		{
			PROFILE_SCOPE( "vkCreateComputePipelines" );
			VkPipeline next = VK_NULL_HANDLE;
			if ( vkCreateComputePipelines( device, VK_NULL_HANDLE, 1, &ci, nullptr, &next ) != VK_SUCCESS ) {
				vkDestroyShaderModule( device, mod, nullptr );
				return ( false );
			}
			if ( pipeline != VK_NULL_HANDLE ) vkDestroyPipeline( device, pipeline, nullptr );
			pipeline = next;
		}
		vkDestroyShaderModule( device, mod, nullptr );
		{
			PROFILE_SCOPE( "setDebugName" );
			setDebugName( device, VK_OBJECT_TYPE_PIPELINE_LAYOUT, uint64_t( layout ), ( cfg.name + "_Layout" ).c_str() );
			setDebugName( device, VK_OBJECT_TYPE_PIPELINE, uint64_t( pipeline ), cfg.name.c_str() );
		}
		return ( true );
	}

	bool initGraphics( VkDevice device, const shaderCompiler_t& compiler, const rasterConfig_t& cfg ) {
		PROFILE_SCOPE( fmt::format( "initGraphics ({})", cfg.name ) );
		std::vector< uint32_t > vertSpv, fragSpv;
		{
			PROFILE_SCOPE( "compileToSpirv" );
			vertSpv = compiler.compileToSpirv( cfg.shaderPathVert, EShLangVertex );
			fragSpv = compiler.compileToSpirv( cfg.shaderPathFrag, EShLangFragment );
		}
		VkShaderModule vert = VK_NULL_HANDLE;
		VkShaderModule frag = VK_NULL_HANDLE;
		{
			PROFILE_SCOPE( "createShaderModule" );
			vert = createShaderModule( device, vertSpv );
			frag = createShaderModule( device, fragSpv );
		}
		if ( vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE ) {
			if ( vert != VK_NULL_HANDLE ) vkDestroyShaderModule( device, vert, nullptr );
			if ( frag != VK_NULL_HANDLE ) vkDestroyShaderModule( device, frag, nullptr );
			return ( false );
		}
		if ( dsl != VK_NULL_HANDLE ) vkDestroyDescriptorSetLayout( device, dsl, nullptr );
		if ( layout != VK_NULL_HANDLE ) vkDestroyPipelineLayout( device, layout, nullptr );
		type		     = pipelineType_t::GRAPHICS;
		rasterCfg	     = cfg;
		descriptors	     = cfg.descriptors;
		imageBarriers	     = cfg.imageBarriers;
		dynamicImageBarriers = cfg.dynamicImageBarriers;
		bufferBarriers	     = cfg.bufferBarriers;

		descriptorLayoutBuilder_t lb;
		for ( const auto& d : descriptors )
			lb.addBinding( d.index, d.type );
		dsl = lb.build( device, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT );
		setDebugName( device, VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT, uint64_t( dsl ), ( cfg.name + "_DSL" ).c_str() );

		VkPushConstantRange pc		      = { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, 0,
							  sizeof( pushConstants_t ) };
		VkDescriptorSetLayout layouts[ 2 ]    = { globalDsl, dsl };
		uint32_t layoutCount		      = ( globalDsl != VK_NULL_HANDLE ) ? 2u : 1u;
		const VkDescriptorSetLayout* pLayouts = ( globalDsl != VK_NULL_HANDLE ) ? layouts : &dsl;
		VkPipelineLayoutCreateInfo li	      = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, layoutCount, pLayouts, 1, &pc };
		{
			PROFILE_SCOPE( "vkCreatePipelineLayout" );
			VK_CHECK( vkCreatePipelineLayout( device, &li, nullptr, &layout ) );
		}

		pipelineBuilder_t pb;
		pb.pipelineLayout = layout;
		pb.setShaders( vert, frag );
		pb.setTopology( cfg.topology );
		pb.setCullMode( VK_CULL_MODE_NONE );
		pb.setBlendMode( cfg.blendMode );
		pb.setColorFormat( cfg.drawImage ? cfg.drawImage->format : VK_FORMAT_B8G8R8A8_UNORM,
				   cfg.pickImage ? cfg.pickImage->format : VK_FORMAT_UNDEFINED );
		if ( cfg.depthImage ) pb.setDepthFormat( cfg.depthImage->format );
		pb.setDepthTest( cfg.depthWrite, cfg.depthTest, cfg.depthOp, cfg.minDepth, cfg.maxDepth );

		VkPipeline next = VK_NULL_HANDLE;
		{
			PROFILE_SCOPE( "vkCreateGraphicsPipelines" );
			next = pb.build( device );
		}
		vkDestroyShaderModule( device, vert, nullptr );
		vkDestroyShaderModule( device, frag, nullptr );
		if ( next == VK_NULL_HANDLE ) return ( false );
		if ( pipeline != VK_NULL_HANDLE ) vkDestroyPipeline( device, pipeline, nullptr );
		pipeline = next;
		{
			PROFILE_SCOPE( "setDebugName" );
			setDebugName( device, VK_OBJECT_TYPE_PIPELINE_LAYOUT, uint64_t( layout ), ( cfg.name + "_Layout" ).c_str() );
			setDebugName( device, VK_OBJECT_TYPE_PIPELINE, uint64_t( pipeline ), cfg.name.c_str() );
		}
		return ( true );
	}
	void bindDescriptors( VkCommandBuffer cmd, VkDevice device, descriptorAllocator_t& allocator ) {
		if ( descriptors.empty() ) return;
		VkDescriptorSet ds = allocator.allocate( device, dsl );
		descriptorWriter_t writer;
		for ( const auto& d : descriptors )
			d.write( writer );
		writer.updateSet( device, ds );
		uint32_t setIdx	       = ( globalDsl != VK_NULL_HANDLE ) ? 1u : 0u;
		VkPipelineBindPoint bp = ( type == pipelineType_t::COMPUTE ) ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS;
		vkCmdBindDescriptorSets( cmd, bp, layout, setIdx, 1, &ds, 0, nullptr );
	}

	std::function< int( VkCommandBuffer, const std::string& ) >* beginHook = nullptr;
	std::function< void( VkCommandBuffer, int ) >* endHook		       = nullptr;
	void invoke( VkCommandBuffer cmd, VkDevice device, descriptorAllocator_t& allocator, uint32_t wangSeed, uint32_t frame ) {
		int _profIdx =
		    ( beginHook && *beginHook ) ? ( *beginHook )( cmd, type == pipelineType_t::COMPUTE ? computeCfg.name : rasterCfg.name ) : -1;
		for ( const auto& d : descriptors )
			d.transitionIfNeeded( cmd );
		if ( type == pipelineType_t::GRAPHICS ) {
			if ( rasterCfg.drawImage ) vk::syncImage( cmd, *rasterCfg.drawImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
			if ( rasterCfg.pickImage ) vk::syncImage( cmd, *rasterCfg.pickImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
			if ( rasterCfg.depthImage )
				vk::syncImage( cmd, *rasterCfg.depthImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, true );
		}
		pushConstants.wangSeed = wangSeed;
		pushConstants.frame    = frame;
		if ( type == pipelineType_t::COMPUTE ) {
			vkCmdBindPipeline( cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline );
			if ( !computeCfg.customDescriptorWrite ) bindDescriptors( cmd, device, allocator );
			if ( computeCfg.updatePushConstants )
				computeCfg.updatePushConstants( cmd, *this );
			else
				vkCmdPushConstants( cmd, layout,
						    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, 0,
						    sizeof( pushConstants_t ), &pushConstants );
			if ( computeCfg.dispatch ) computeCfg.dispatch( cmd );
		} else if ( type == pipelineType_t::GRAPHICS ) {
			VkExtent2D extent = rasterCfg.getRenderResolution
						? rasterCfg.getRenderResolution()
						: VkExtent2D{ rasterCfg.drawImage->extent.width, rasterCfg.drawImage->extent.height };
			VkClearValue colorClear{};
			colorClear.color = {
			    { rasterCfg.clearColorValue.r, rasterCfg.clearColorValue.g, rasterCfg.clearColorValue.b, rasterCfg.clearColorValue.a } };
			VkRenderingAttachmentInfo colorAtts[ 2 ]{};
			colorAtts[ 0 ]	  = vk::attachmentInfo( rasterCfg.drawImage->imageView[ 0 ], rasterCfg.clearColor ? &colorClear : nullptr );
			uint32_t attCount = 1;
			if ( rasterCfg.pickImage ) {
				VkClearValue pickClear{};
				pickClear.color.uint32[ 0 ] = 0u;
				colorAtts[ 1 ] = vk::attachmentInfo( rasterCfg.pickImage->imageView[ 0 ], rasterCfg.clearPick ? &pickClear : nullptr,
								     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
				attCount       = 2;
			}
			VkClearValue depthClear{};
			depthClear.depthStencil = { 0.0f, 0 };
			VkRenderingAttachmentInfo depthAtt{};
			if ( rasterCfg.depthImage )
				depthAtt = vk::attachmentInfo( rasterCfg.depthImage->imageView[ 0 ], rasterCfg.clearDepth ? &depthClear : nullptr,
							       VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL );
			VkRenderingInfo ri	= vk::renderingInfo( extent, colorAtts, rasterCfg.depthImage ? &depthAtt : nullptr );
			ri.colorAttachmentCount = attCount;
			vkCmdBeginRendering( cmd, &ri );
			vkCmdBindPipeline( cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline );
			VkViewport vp{ 0.0f, 0.0f, float( extent.width ), float( extent.height ), 0.0f, 1.0f };
			VkRect2D scissor{ { 0, 0 }, extent };
			vkCmdSetViewport( cmd, 0, 1, &vp );
			vkCmdSetScissor( cmd, 0, 1, &scissor );
			bindDescriptors( cmd, device, allocator );
			if ( rasterCfg.updatePushConstants )
				rasterCfg.updatePushConstants( cmd, *this );
			else
				vkCmdPushConstants( cmd, layout,
						    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, 0,
						    sizeof( pushConstants_t ), &pushConstants );
			if ( rasterCfg.dispatch ) rasterCfg.dispatch( cmd );
			if ( rasterCfg.defaultEndRendering ) vkCmdEndRendering( cmd );
		}
		if ( _profIdx >= 0 && endHook && *endHook ) ( *endHook )( cmd, _profIdx );
		if ( !imageBarriers.empty() || !dynamicImageBarriers.empty() || !bufferBarriers.empty() ) {
			std::vector< VkImageMemoryBarrier2 > resolvedBarriers = imageBarriers;
			resolvedBarriers.reserve( resolvedBarriers.size() + dynamicImageBarriers.size() );
			for ( const auto& [ imgPtr, barrier ] : dynamicImageBarriers ) {
				if ( imgPtr && imgPtr->image != VK_NULL_HANDLE ) {
					VkImageMemoryBarrier2 b = barrier;
					b.image			= imgPtr->image;
					resolvedBarriers.push_back( b );
				}
			}
			VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
			dep.imageMemoryBarrierCount  = uint32_t( resolvedBarriers.size() );
			dep.pImageMemoryBarriers     = resolvedBarriers.data();
			dep.bufferMemoryBarrierCount = uint32_t( bufferBarriers.size() );
			dep.pBufferMemoryBarriers    = bufferBarriers.data();
			vkCmdPipelineBarrier2( cmd, &dep );
		}
	}
};

struct pipelineManager_t {
	VkDevice device			= VK_NULL_HANDLE;
	VkDescriptorSetLayout globalDsl = VK_NULL_HANDLE;
	shaderCompiler_t compiler;
	std::unordered_map< std::string, pipeline_t > pipelines;
	std::function< int( VkCommandBuffer, const std::string& ) > onBeginPass;
	std::function< void( VkCommandBuffer, int ) > onEndPass;

	void init( VkDevice dev, VkDescriptorSetLayout globalLayout = VK_NULL_HANDLE ) {
		device	  = dev;
		globalDsl = globalLayout;
	}

	bool add( const computeConfig_t& cfg ) {
		pipeline_t p;
		p.globalDsl = globalDsl;
		if ( !p.initCompute( device, compiler, cfg ) ) return ( false );
		if ( auto it = pipelines.find( cfg.name ); it != pipelines.end() ) it->second.destroy( device );
		p.beginHook	      = &onBeginPass;
		p.endHook	      = &onEndPass;
		pipelines[ cfg.name ] = std::move( p );
		return ( true );
	}

	bool add( const rasterConfig_t& cfg ) {
		pipeline_t p;
		p.globalDsl = globalDsl;
		if ( !p.initGraphics( device, compiler, cfg ) ) return ( false );
		if ( auto it = pipelines.find( cfg.name ); it != pipelines.end() ) it->second.destroy( device );
		p.beginHook	      = &onBeginPass;
		p.endHook	      = &onEndPass;
		pipelines[ cfg.name ] = std::move( p );
		return ( true );
	}

	pipeline_t* get( const std::string& name ) {
		auto it = pipelines.find( name );
		return ( it != pipelines.end() ) ? &it->second : nullptr;
	}

	void reinitialize() { reloadAll(); }

	void reloadAll() {
		for ( auto& [ name, p ] : pipelines ) {
			if ( p.type == pipelineType_t::COMPUTE )
				p.initCompute( device, compiler, p.computeCfg );
			else if ( p.type == pipelineType_t::GRAPHICS )
				p.initGraphics( device, compiler, p.rasterCfg );
		}
	}

	void shutdown() {
		for ( auto& [ name, p ] : pipelines )
			p.destroy( device );
		pipelines.clear();
	}
};

#endif
