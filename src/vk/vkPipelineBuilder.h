#ifndef VKPIPELINEBUILDER_H
#define VKPIPELINEBUILDER_H

#include "vkHelpers.h"
#include <span>
#include <vector>

enum class blendMode_t { NONE, ADDITIVE, ALPHA };

inline VkShaderModule createShaderModule( VkDevice device, std::span< const uint32_t > spirv ) {
	if ( spirv.empty() ) return ( VK_NULL_HANDLE );
	VkShaderModuleCreateInfo info = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
	info.codeSize		      = spirv.size_bytes();
	info.pCode		      = spirv.data();
	VkShaderModule mod	      = VK_NULL_HANDLE;
	if ( vkCreateShaderModule( device, &info, nullptr, &mod ) != VK_SUCCESS ) {
		fmt::print( stderr, "Failed to create VkShaderModule\n" );
		return ( VK_NULL_HANDLE );
	}
	return ( mod );
}

struct pipelineBuilder_t {
	std::vector< VkPipelineShaderStageCreateInfo > shaderStages;
	VkPipelineInputAssemblyStateCreateInfo inputAssembly = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
	VkPipelineRasterizationStateCreateInfo rasterizer    = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
	VkPipelineColorBlendAttachmentState colorBlend	     = {};
	VkPipelineColorBlendAttachmentState colorBlend2	     = {};
	VkPipelineMultisampleStateCreateInfo multisampling   = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
	VkPipelineDepthStencilStateCreateInfo depthStencil   = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
	VkPipelineRenderingCreateInfo renderInfo	     = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
	VkPipelineLayout pipelineLayout			     = VK_NULL_HANDLE;
	VkFormat colorFormats[ 2 ]			     = { VK_FORMAT_UNDEFINED, VK_FORMAT_UNDEFINED };
	uint32_t colorAttachmentCount			     = 1;

	pipelineBuilder_t() { clear(); }

	void clear() {
		shaderStages.clear();
		inputAssembly			   = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
		rasterizer			   = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
		colorBlend			   = {};
		colorBlend2			   = {};
		multisampling			   = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
		depthStencil			   = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
		renderInfo			   = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
		pipelineLayout			   = VK_NULL_HANDLE;
		colorFormats[ 0 ]		   = VK_FORMAT_UNDEFINED;
		colorFormats[ 1 ]		   = VK_FORMAT_UNDEFINED;
		colorAttachmentCount		   = 1;
		rasterizer.polygonMode		   = VK_POLYGON_MODE_FILL;
		rasterizer.lineWidth		   = 1.0f;
		multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
		colorBlend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
		colorBlend2.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
	}

	void setShaders( VkShaderModule vert, VkShaderModule frag ) {
		shaderStages = {
		    { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr },
		    { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr } };
	}

	void setTopology( VkPrimitiveTopology topo ) { inputAssembly.topology = topo; }

	void setCullMode( VkCullModeFlags cull, VkFrontFace face = VK_FRONT_FACE_CLOCKWISE ) {
		rasterizer.cullMode  = cull;
		rasterizer.frontFace = face;
	}

	void setBlendMode( blendMode_t mode ) {
		colorBlend.blendEnable = ( mode != blendMode_t::NONE ) ? VK_TRUE : VK_FALSE;
		if ( mode == blendMode_t::ADDITIVE ) {
			colorBlend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
			colorBlend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
			colorBlend.colorBlendOp	       = VK_BLEND_OP_ADD;
			colorBlend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
			colorBlend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
			colorBlend.alphaBlendOp	       = VK_BLEND_OP_ADD;
		} else if ( mode == blendMode_t::ALPHA ) {
			colorBlend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
			colorBlend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
			colorBlend.colorBlendOp	       = VK_BLEND_OP_ADD;
			colorBlend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
			colorBlend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
			colorBlend.alphaBlendOp	       = VK_BLEND_OP_ADD;
		}
	}

	void setColorFormat( VkFormat fmt, VkFormat fmt2 = VK_FORMAT_UNDEFINED ) {
		colorFormats[ 0 ]		   = fmt;
		colorFormats[ 1 ]		   = fmt2;
		colorAttachmentCount		   = ( fmt2 != VK_FORMAT_UNDEFINED ) ? 2u : 1u;
		renderInfo.colorAttachmentCount	   = colorAttachmentCount;
		renderInfo.pColorAttachmentFormats = colorFormats;
	}

	void setDepthFormat( VkFormat fmt ) { renderInfo.depthAttachmentFormat = fmt; }

	void setDepthTest( bool write, bool test, VkCompareOp op = VK_COMPARE_OP_GREATER_OR_EQUAL, float minD = 0.0f, float maxD = 1.0f ) {
		depthStencil.depthTestEnable	   = test ? VK_TRUE : VK_FALSE;
		depthStencil.depthWriteEnable	   = write ? VK_TRUE : VK_FALSE;
		depthStencil.depthCompareOp	   = op;
		depthStencil.depthBoundsTestEnable = ( minD != 0.0f || maxD != 1.0f ) ? VK_TRUE : VK_FALSE;
		depthStencil.minDepthBounds	   = minD;
		depthStencil.maxDepthBounds	   = maxD;
	}

	VkPipeline build( VkDevice device ) const {
		VkPipelineViewportStateCreateInfo vp = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr };
		VkPipelineColorBlendAttachmentState blends[ 2 ] = { colorBlend, colorBlend2 };
		VkPipelineColorBlendStateCreateInfo cb		= { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
		cb.logicOp					= VK_LOGIC_OP_COPY;
		cb.attachmentCount				= colorAttachmentCount;
		cb.pAttachments					= blends;
		VkPipelineVertexInputStateCreateInfo vi		= { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
		VkDynamicState dynStates[]			= { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
		VkPipelineDynamicStateCreateInfo dyn		= { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2, dynStates };

		VkGraphicsPipelineCreateInfo info = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &renderInfo };
		info.stageCount			  = uint32_t( shaderStages.size() );
		info.pStages			  = shaderStages.data();
		info.pVertexInputState		  = &vi;
		info.pInputAssemblyState	  = &inputAssembly;
		info.pViewportState		  = &vp;
		info.pRasterizationState	  = &rasterizer;
		info.pMultisampleState		  = &multisampling;
		info.pColorBlendState		  = &cb;
		info.pDepthStencilState		  = &depthStencil;
		info.pDynamicState		  = &dyn;
		info.layout			  = pipelineLayout;

		VkPipeline out = VK_NULL_HANDLE;
		if ( vkCreateGraphicsPipelines( device, VK_NULL_HANDLE, 1, &info, nullptr, &out ) != VK_SUCCESS ) {
			fmt::print( stderr, "Failed to create graphics pipeline\n" );
			return ( VK_NULL_HANDLE );
		}
		return ( out );
	}
};

#endif