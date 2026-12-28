// =============================================================================
// bindlessRegistry.h - Global Vulkan 1.3 Bindless Descriptor & Sampler Pool
//   - Allocates one persistent UPDATE_AFTER_BIND descriptor set (set = 0)
//   - Manages uint32_t slot handles for SAMPLED_IMAGE & STORAGE_IMAGE arrays
//   - Creates the 6 fixed default VkSampler objects once at startup
// =============================================================================
#ifndef BINDLESSREGISTRY_H
#define BINDLESSREGISTRY_H

#include "bindlessTypes.h"
#include <array>
#include <cstdint>
#include <fmt/format.h>
#include <vector>
#include <volk.h>

struct bindlessRegistry_t {
	VkDevice device = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkDescriptorSetLayout layout = VK_NULL_HANDLE;
	VkDescriptorSet descriptorSet = VK_NULL_HANDLE;

	std::array< VkSampler, bindless::DEFAULT_SAMPLER_COUNT > samplers{};
	uint32_t nextTextureSlot = 0;
	uint32_t nextStorageSlot = 0;
	uint32_t nextUTextureSlot = 0;
	std::vector< uint32_t > freeTextureSlots;
	std::vector< uint32_t > freeStorageSlots;
	std::vector< uint32_t > freeUTextureSlots;

	void init( VkDevice dev ) {
		device = dev;

		// 1. Descriptor pool with UPDATE_AFTER_BIND
		const std::array< VkDescriptorPoolSize, 4 > poolSizes = { { { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, bindless::MAX_BINDLESS_TEXTURES }, { VK_DESCRIPTOR_TYPE_SAMPLER, bindless::MAX_BINDLESS_SAMPLERS }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, bindless::MAX_BINDLESS_STORAGE }, { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, bindless::MAX_BINDLESS_TEXTURES } } };

		VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
		poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
		poolInfo.maxSets = 1;
		poolInfo.poolSizeCount = uint32_t( poolSizes.size() );
		poolInfo.pPoolSizes = poolSizes.data();
		vkCreateDescriptorPool( device, &poolInfo, nullptr, &pool );

		// 2. Descriptor set layout with PARTIALLY_BOUND + UPDATE_AFTER_BIND
		const std::array< VkDescriptorSetLayoutBinding, 4 > bindings = { { { bindless::BINDING_SAMPLED_IMAGES, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, bindless::MAX_BINDLESS_TEXTURES, VK_SHADER_STAGE_ALL, nullptr }, { bindless::BINDING_SAMPLERS, VK_DESCRIPTOR_TYPE_SAMPLER, bindless::MAX_BINDLESS_SAMPLERS, VK_SHADER_STAGE_ALL, nullptr }, { bindless::BINDING_STORAGE_IMAGES, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, bindless::MAX_BINDLESS_STORAGE, VK_SHADER_STAGE_ALL, nullptr }, { bindless::BINDING_SAMPLED_UIMAGES, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, bindless::MAX_BINDLESS_TEXTURES, VK_SHADER_STAGE_ALL, nullptr } } };

		const std::array< VkDescriptorBindingFlags, 4 > bindingFlags = { { VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT } };

		VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO };
		flagsInfo.bindingCount = uint32_t( bindingFlags.size() );
		flagsInfo.pBindingFlags = bindingFlags.data();

		VkDescriptorSetLayoutCreateInfo layoutInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
		layoutInfo.pNext = &flagsInfo;
		layoutInfo.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
		layoutInfo.bindingCount = uint32_t( bindings.size() );
		layoutInfo.pBindings = bindings.data();
		vkCreateDescriptorSetLayout( device, &layoutInfo, nullptr, &layout );

		// 3. Allocate the single global descriptor set
		VkDescriptorSetAllocateInfo allocInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
		allocInfo.descriptorPool = pool;
		allocInfo.descriptorSetCount = 1;
		allocInfo.pSetLayouts = &layout;
		vkAllocateDescriptorSets( device, &allocInfo, &descriptorSet );

		createDefaultSamplers();
	}

	void createDefaultSamplers() {
		struct samplerSpec_t {
			VkFilter filter;
			VkSamplerMipmapMode mip;
			VkSamplerAddressMode addr;
			VkBorderColor border;
		};

		const samplerSpec_t specs[ bindless::DEFAULT_SAMPLER_COUNT ] = { { VK_FILTER_NEAREST, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK }, { VK_FILTER_NEAREST, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK }, { VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK }, { VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK }, { VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK }, { VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE } };

		for ( uint32_t i = 0; i < bindless::DEFAULT_SAMPLER_COUNT; ++i ) {
			VkSamplerCreateInfo info{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
			info.magFilter = specs[ i ].filter;
			info.minFilter = specs[ i ].filter;
			info.mipmapMode = specs[ i ].mip;
			info.addressModeU = specs[ i ].addr;
			info.addressModeV = specs[ i ].addr;
			info.addressModeW = specs[ i ].addr;
			info.borderColor = specs[ i ].border;
			info.maxLod = VK_LOD_CLAMP_NONE;
			vkCreateSampler( device, &info, nullptr, &samplers[ i ] );

			VkDescriptorImageInfo imgInfo{};
			imgInfo.sampler = samplers[ i ];

			VkWriteDescriptorSet write{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
			write.dstSet = descriptorSet;
			write.dstBinding = bindless::BINDING_SAMPLERS;
			write.dstArrayElement = i;
			write.descriptorCount = 1;
			write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
			write.pImageInfo = &imgInfo;
			vkUpdateDescriptorSets( device, 1, &write, 0, nullptr );
		}
	}

	uint32_t registerSampledImage( VkImageView view, VkImageLayout imgLayout = VK_IMAGE_LAYOUT_GENERAL ) {
		uint32_t slot = bindless::INVALID_HANDLE;
		if ( !freeTextureSlots.empty() ) {
			slot = freeTextureSlots.back();
			freeTextureSlots.pop_back();
		} else if ( nextTextureSlot < bindless::MAX_BINDLESS_TEXTURES ) {
			slot = nextTextureSlot++;
		} else {
			fmt::print( stderr, "bindlessRegistry: exceeded MAX_BINDLESS_TEXTURES!\n" );
			return ( bindless::INVALID_HANDLE );
		}

		VkDescriptorImageInfo imgInfo{};
		imgInfo.imageView = view;
		imgInfo.imageLayout = imgLayout;

		VkWriteDescriptorSet write{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
		write.dstSet = descriptorSet;
		write.dstBinding = bindless::BINDING_SAMPLED_IMAGES;
		write.dstArrayElement = slot;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
		write.pImageInfo = &imgInfo;
		vkUpdateDescriptorSets( device, 1, &write, 0, nullptr );
		return ( slot );
	}

	uint32_t registerStorageImage( VkImageView view, VkImageLayout imgLayout = VK_IMAGE_LAYOUT_GENERAL ) {
		uint32_t slot = bindless::INVALID_HANDLE;
		if ( !freeStorageSlots.empty() ) {
			slot = freeStorageSlots.back();
			freeStorageSlots.pop_back();
		} else if ( nextStorageSlot < bindless::MAX_BINDLESS_STORAGE ) {
			slot = nextStorageSlot++;
		} else {
			fmt::print( stderr, "bindlessRegistry: exceeded MAX_BINDLESS_STORAGE!\n" );
			return ( bindless::INVALID_HANDLE );
		}

		VkDescriptorImageInfo imgInfo{};
		imgInfo.imageView = view;
		imgInfo.imageLayout = imgLayout;

		VkWriteDescriptorSet write{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
		write.dstSet = descriptorSet;
		write.dstBinding = bindless::BINDING_STORAGE_IMAGES;
		write.dstArrayElement = slot;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
		write.pImageInfo = &imgInfo;
		vkUpdateDescriptorSets( device, 1, &write, 0, nullptr );
		return ( slot );
	}

	void unregisterSampledImage( uint32_t slot ) {
		if ( slot != bindless::INVALID_HANDLE ) freeTextureSlots.push_back( slot );
	}

	void unregisterStorageImage( uint32_t slot ) {
		if ( slot != bindless::INVALID_HANDLE ) freeStorageSlots.push_back( slot );
	}

	uint32_t registerSampledUintImage( VkImageView view, VkImageLayout imgLayout = VK_IMAGE_LAYOUT_GENERAL ) {
		uint32_t slot = bindless::INVALID_HANDLE;
		if ( !freeUTextureSlots.empty() ) {
			slot = freeUTextureSlots.back();
			freeUTextureSlots.pop_back();
		} else if ( nextUTextureSlot < bindless::MAX_BINDLESS_TEXTURES ) {
			slot = nextUTextureSlot++;
		} else {
			fmt::print( stderr, "bindlessRegistry: exceeded MAX_BINDLESS_TEXTURES (uint)!\n" );
			return ( bindless::INVALID_HANDLE );
		}

		VkDescriptorImageInfo imgInfo{};
		imgInfo.imageView = view;
		imgInfo.imageLayout = imgLayout;

		VkWriteDescriptorSet write{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
		write.dstSet = descriptorSet;
		write.dstBinding = bindless::BINDING_SAMPLED_UIMAGES;
		write.dstArrayElement = slot;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
		write.pImageInfo = &imgInfo;
		vkUpdateDescriptorSets( device, 1, &write, 0, nullptr );
		return ( slot );
	}

	void unregisterSampledUintImage( uint32_t slot ) {
		if ( slot != bindless::INVALID_HANDLE ) freeUTextureSlots.push_back( slot );
	}

	void shutdown( VkDevice dev ) {
		for ( VkSampler s : samplers ) {
			if ( s != VK_NULL_HANDLE ) vkDestroySampler( dev, s, nullptr );
		}
		samplers.fill( VK_NULL_HANDLE );
		if ( layout != VK_NULL_HANDLE ) {
			vkDestroyDescriptorSetLayout( dev, layout, nullptr );
			layout = VK_NULL_HANDLE;
		}
		if ( pool != VK_NULL_HANDLE ) {
			vkDestroyDescriptorPool( dev, pool, nullptr );
			pool = VK_NULL_HANDLE;
		}
	}
};

#endif
