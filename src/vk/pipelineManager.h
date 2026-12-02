// =============================================================================
// pipelineManager.h - Declarative Compute & Graphics Pipeline Manager
//   - Unified computeConfig_t and rasterConfig_t pass descriptors
//   - Lazy lambda resource evaluation (supports dynamic resize & double-buffering)
//   - Built-in default per-frame descriptor allocation and push constants
//   - Non-destructive hot-reload (keeps existing pipeline alive on compile error)
//   - Post-pass Synchronization2 image and buffer memory barriers
// =============================================================================
#ifndef PIPELINEMANAGER_H
#define PIPELINEMANAGER_H

#include "vkPipelineBuilder.h"
#include "vkDescriptors.h"
#include "shaderCompiler.h"
#include <unordered_map>
#include <memory>
#include <string>

struct pushConstants_t {
	uint32_t wangSeed = 0;
	uint32_t frame    = 0;
	uint32_t param0   = 0;
	uint32_t param1   = 0;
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
};

struct descriptorItem_t {
	uint32_t index = 0;
	VkDescriptorType type = VK_DESCRIPTOR_TYPE_MAX_ENUM;
	std::function< resource_t() > get;
	VkSampler sampler = VK_NULL_HANDLE;
	VkImageLayout layout = VK_IMAGE_LAYOUT_GENERAL;
	size_t size = 0;
	size_t offset = 0;

	descriptorItem_t( uint32_t idx, VkDescriptorType t, VkSampler samp, std::function< resource_t() > fn, VkImageLayout lay = VK_IMAGE_LAYOUT_GENERAL )
		: index( idx ), type( t ), get( std::move( fn ) ), sampler( samp ), layout( lay ) {}

	descriptorItem_t( uint32_t idx, VkDescriptorType t, size_t sz, size_t off, std::function< resource_t() > fn )
		: index( idx ), type( t ), get( std::move( fn ) ), size( sz ), offset( off ) {}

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
	std::vector< VkBufferMemoryBarrier2 > bufferBarriers;

	allocatedImage_t* drawImage  = nullptr;
	allocatedImage_t* depthImage = nullptr;
	VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkCompareOp depthOp          = VK_COMPARE_OP_GREATER_OR_EQUAL;
	blendMode_t blendMode        = blendMode_t::NONE;
	float lineWidth              = 1.0f;
	float minDepth               = 0.0f;
	float maxDepth               = 1.0f;
	glm::vec4 clearColorValue    = glm::vec4( 0.0f, 0.0f, 0.0f, 1.0f );
	bool clearColor              = false;
	bool clearDepth              = false;
	bool depthTest               = true;
	bool depthWrite              = true;
	bool defaultEndRendering     = true;
};

struct pipeline_t {
	pipelineType_t type          = pipelineType_t::NONE;
	VkPipeline pipeline          = VK_NULL_HANDLE;
	VkPipelineLayout layout      = VK_NULL_HANDLE;
	VkDescriptorSetLayout dsl    = VK_NULL_HANDLE;
	pushConstants_t pushConstants{};

	computeConfig_t computeCfg;
	rasterConfig_t rasterCfg;
	std::vector< descriptorItem_t > descriptors;
	std::vector< VkImageMemoryBarrier2 > imageBarriers;
	std::vector< VkBufferMemoryBarrier2 > bufferBarriers;

	void destroy( VkDevice device ) {
		if ( pipeline != VK_NULL_HANDLE ) vkDestroyPipeline( device, pipeline, nullptr );
		if ( layout != VK_NULL_HANDLE )   vkDestroyPipelineLayout( device, layout, nullptr );
		if ( dsl != VK_NULL_HANDLE )      vkDestroyDescriptorSetLayout( device, dsl, nullptr );
		pipeline = VK_NULL_HANDLE; layout = VK_NULL_HANDLE; dsl = VK_NULL_HANDLE;
	}

	bool initCompute( VkDevice device, const shaderCompiler_t& compiler, const computeConfig_t& cfg ) {
		auto spirv = compiler.compileToSpirv( cfg.shaderPath, EShLangCompute );
		VkShaderModule mod = createShaderModule( device, spirv );
		if ( mod == VK_NULL_HANDLE ) return ( false );

		destroy( device );
		type = pipelineType_t::COMPUTE;
		computeCfg = cfg;
		descriptors = cfg.descriptors;
		imageBarriers = cfg.imageBarriers;
		bufferBarriers = cfg.bufferBarriers;

		descriptorLayoutBuilder_t lb;
		for ( const auto& d : descriptors ) lb.addBinding( d.index, d.type );
		dsl = lb.build( device, VK_SHADER_STAGE_COMPUTE_BIT );

		VkPushConstantRange pc = { VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof( pushConstants_t ) };
		VkPipelineLayoutCreateInfo li = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &dsl, 1, &pc };
		VK_CHECK( vkCreatePipelineLayout( device, &li, nullptr, &layout ) );

		VkPipelineShaderStageCreateInfo stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, mod, "main", nullptr };
		VkComputePipelineCreateInfo ci = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, nullptr, 0, stage, layout, VK_NULL_HANDLE, 0 };
		VK_CHECK( vkCreateComputePipelines( device, VK_NULL_HANDLE, 1, &ci, nullptr, &pipeline ) );
		vkDestroyShaderModule( device, mod, nullptr );

		setDebugName( device, VK_OBJECT_TYPE_PIPELINE, uint64_t( pipeline ), cfg.name.c_str() );
		return ( true );
	}

	bool initGraphics( VkDevice device, const shaderCompiler_t& compiler, const rasterConfig_t& cfg ) {
		auto vertSpv = compiler.compileToSpirv( cfg.shaderPathVert, EShLangVertex );
		auto fragSpv = compiler.compileToSpirv( cfg.shaderPathFrag, EShLangFragment );
		VkShaderModule vert = createShaderModule( device, vertSpv );
		VkShaderModule frag = createShaderModule( device, fragSpv );
		if ( vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE ) {
			if ( vert != VK_NULL_HANDLE ) vkDestroyShaderModule( device, vert, nullptr );
			if ( frag != VK_NULL_HANDLE ) vkDestroyShaderModule( device, frag, nullptr );
			return ( false );
		}

		destroy( device );
		type = pipelineType_t::GRAPHICS;
		rasterCfg = cfg;
		descriptors = cfg.descriptors;
		imageBarriers = cfg.imageBarriers;
		bufferBarriers = cfg.bufferBarriers;

		descriptorLayoutBuilder_t lb;
		for ( const auto& d : descriptors ) lb.addBinding( d.index, d.type );
		dsl = lb.build( device, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT );

		VkPushConstantRange pc = { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof( pushConstants_t ) };
		VkPipelineLayoutCreateInfo li = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &dsl, 1, &pc };
		VK_CHECK( vkCreatePipelineLayout( device, &li, nullptr, &layout ) );

		pipelineBuilder_t pb;
		pb.pipelineLayout = layout;
		pb.setShaders( vert, frag );
		pb.setTopology( cfg.topology );
		pb.setBlendMode( cfg.blendMode );
		pb.rasterizer.lineWidth = cfg.lineWidth;
		pb.setColorFormat( cfg.drawImage->format );
		pb.setDepthTest( cfg.depthWrite, cfg.depthTest, cfg.depthOp, cfg.minDepth, cfg.maxDepth );
		if ( ( cfg.depthWrite || cfg.depthTest ) && cfg.depthImage ) pb.setDepthFormat( cfg.depthImage->format );
		pipeline = pb.build( device );

		vkDestroyShaderModule( device, vert, nullptr );
		vkDestroyShaderModule( device, frag, nullptr );
		setDebugName( device, VK_OBJECT_TYPE_PIPELINE, uint64_t( pipeline ), cfg.name.c_str() );
		return ( true );
	}

	void beginRendering( VkCommandBuffer cmd ) {
		VkExtent2D ext = rasterCfg.getRenderResolution ? rasterCfg.getRenderResolution()
			: VkExtent2D{ rasterCfg.drawImage->extent.width, rasterCfg.drawImage->extent.height };
		VkRenderingAttachmentInfo color = vk::attachmentInfo( rasterCfg.drawImage->imageView[ 0 ], nullptr, VK_IMAGE_LAYOUT_GENERAL );
		const bool useDepth = ( rasterCfg.depthTest || rasterCfg.depthWrite ) && rasterCfg.depthImage;
		VkRenderingAttachmentInfo depth = useDepth
			? vk::attachmentInfo( rasterCfg.depthImage->imageView[ 0 ], nullptr, VK_IMAGE_LAYOUT_GENERAL ) : VkRenderingAttachmentInfo{};
		VkRenderingInfo ri = vk::renderingInfo( ext, &color, useDepth ? &depth : nullptr );

		if ( rasterCfg.clearColor ) {
			VkClearColorValue cv = { { rasterCfg.clearColorValue.x, rasterCfg.clearColorValue.y, rasterCfg.clearColorValue.z, rasterCfg.clearColorValue.w } };
			VkImageSubresourceRange rc = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			vkCmdClearColorImage( cmd, rasterCfg.drawImage->image, VK_IMAGE_LAYOUT_GENERAL, &cv, 1, &rc );
		}
		if ( rasterCfg.clearDepth && useDepth ) {
			VkClearDepthStencilValue dv = { rasterCfg.minDepth, 0 };
			VkImageSubresourceRange rd = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
			vkCmdClearDepthStencilImage( cmd, rasterCfg.depthImage->image, VK_IMAGE_LAYOUT_GENERAL, &dv, 1, &rd );
		}

		vkCmdBeginRendering( cmd, &ri );
		VkViewport vp = { 0.0f, 0.0f, float( ext.width ), float( ext.height ), rasterCfg.minDepth, rasterCfg.maxDepth };
		VkRect2D sc = { { 0, 0 }, ext };
		vkCmdSetViewport( cmd, 0, 1, &vp );
		vkCmdSetScissor( cmd, 0, 1, &sc );
		vkCmdSetLineWidth( cmd, rasterCfg.lineWidth );
	}

	void invoke( VkCommandBuffer cmd, VkDevice device, descriptorAllocator_t& frameAlloc, uint32_t seed = 0, uint32_t frame = 0 ) {
		const bool isCompute = ( type == pipelineType_t::COMPUTE );
		const bool customDS  = isCompute && computeCfg.customDescriptorWrite;

		if ( !customDS ) {
			VkDescriptorSet ds = frameAlloc.allocate( device, dsl );
			descriptorWriter_t writer;
			for ( const auto& d : descriptors ) d.write( writer );
			writer.updateSet( device, ds );

			const auto bindPt = isCompute ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS;
			vkCmdBindPipeline( cmd, bindPt, pipeline );
			vkCmdBindDescriptorSets( cmd, bindPt, layout, 0, 1, &ds, 0, nullptr );
		}

		if ( !isCompute ) beginRendering( cmd );

		pushConstants.wangSeed = seed;
		pushConstants.frame    = frame;
		auto& customPC = isCompute ? computeCfg.updatePushConstants : rasterCfg.updatePushConstants;
		if ( customPC ) {
			customPC( cmd, *this );
		} else if ( !customDS ) {
			const auto stages = isCompute ? VK_SHADER_STAGE_COMPUTE_BIT : ( VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT );
			vkCmdPushConstants( cmd, layout, stages, 0, sizeof( pushConstants_t ), &pushConstants );
		}

		auto& dispatchFn = isCompute ? computeCfg.dispatch : rasterCfg.dispatch;
		if ( dispatchFn ) dispatchFn( cmd );
		if ( !isCompute && rasterCfg.defaultEndRendering ) vkCmdEndRendering( cmd );

		if ( !bufferBarriers.empty() || !imageBarriers.empty() ) {
			VkDependencyInfo dep = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO, nullptr, 0, 0, nullptr,
				uint32_t( bufferBarriers.size() ), bufferBarriers.data(), uint32_t( imageBarriers.size() ), imageBarriers.data() };
			vkCmdPipelineBarrier2( cmd, &dep );
		}
	}
};

struct pipelineManager_t {
	VkDevice device = VK_NULL_HANDLE;
	shaderCompiler_t compiler;
	std::unordered_map< std::string, pipeline_t > pipelines;

	void add( const computeConfig_t& cfg )  { pipelines[ cfg.name ].initCompute( device, compiler, cfg ); }
	void add( const rasterConfig_t& cfg )   { pipelines[ cfg.name ].initGraphics( device, compiler, cfg ); }
	pipeline_t* get( const std::string& n ) { auto it = pipelines.find( n ); return ( it != pipelines.end() ? &it->second : nullptr ); }

	void reinitialize() {
		for ( auto& [ name, pipe ] : pipelines ) {
			bool ok = ( pipe.type == pipelineType_t::COMPUTE )
				? pipe.initCompute( device, compiler, pipe.computeCfg )
				: pipe.initGraphics( device, compiler, pipe.rasterCfg );
			fmt::print( "[Pipeline] Reload {}: {}\n", name, ok ? "OK" : "FAILED (kept previous)" );
		}
	}

	void destroyAll() {
		for ( auto& [ name, pipe ] : pipelines ) pipe.destroy( device );
		pipelines.clear();
	}
};

#endif
