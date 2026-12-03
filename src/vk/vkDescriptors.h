// =============================================================================
// vkDescriptors.h - Descriptor Set Layout, Writer & Growable Pool Allocator
//   - Declarative descriptorLayoutBuilder_t for compute and graphics stages
//   - Pointer-safe descriptorWriter_t using std::deque for image/buffer infos
//   - Growable descriptorAllocator_t for zero-churn per-frame descriptor sets
// =============================================================================
#ifndef VKDESCRIPTORS_H
#define VKDESCRIPTORS_H

#include "vkTypes.h"
#include <deque>
#include <span>
#include <vector>

struct descriptorLayoutBuilder_t {
	std::vector< VkDescriptorSetLayoutBinding > bindings;

	void addBinding( uint32_t binding, VkDescriptorType type ) {
		VkDescriptorSetLayoutBinding b = {};
		b.binding		       = binding;
		b.descriptorCount	       = 1;
		b.descriptorType	       = type;
		bindings.push_back( b );
	}

	void clear() { bindings.clear(); }

	VkDescriptorSetLayout build( VkDevice device, VkShaderStageFlags stages, void* pNext = nullptr, VkDescriptorSetLayoutCreateFlags flags = 0 ) {
		for ( auto& b : bindings )
			b.stageFlags |= stages;
		VkDescriptorSetLayoutCreateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
		info.pNext			     = pNext;
		info.pBindings			     = bindings.data();
		info.bindingCount		     = uint32_t( bindings.size() );
		info.flags			     = flags;

		VkDescriptorSetLayout layout = VK_NULL_HANDLE;
		VK_CHECK( vkCreateDescriptorSetLayout( device, &info, nullptr, &layout ) );
		return ( layout );
	}
};

struct descriptorWriter_t {
	std::deque< VkDescriptorImageInfo > imageInfos;
	std::deque< VkDescriptorBufferInfo > bufferInfos;
	std::vector< VkWriteDescriptorSet > writes;

	void writeImage( uint32_t binding, VkImageView view, VkSampler sampler, VkImageLayout layout, VkDescriptorType type ) {
		VkDescriptorImageInfo& info = imageInfos.emplace_back( VkDescriptorImageInfo{ sampler, view, layout } );
		VkWriteDescriptorSet write  = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
		write.dstBinding	    = binding;
		write.descriptorCount	    = 1;
		write.descriptorType	    = type;
		write.pImageInfo	    = &info;
		writes.push_back( write );
	}

	void writeBuffer( uint32_t binding, VkBuffer buffer, size_t size, size_t offset, VkDescriptorType type ) {
		VkDescriptorBufferInfo& info = bufferInfos.emplace_back( VkDescriptorBufferInfo{ buffer, offset, size } );
		VkWriteDescriptorSet write   = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
		write.dstBinding	     = binding;
		write.descriptorCount	     = 1;
		write.descriptorType	     = type;
		write.pBufferInfo	     = &info;
		writes.push_back( write );
	}

	void clear() {
		imageInfos.clear();
		bufferInfos.clear();
		writes.clear();
	}

	void updateSet( VkDevice device, VkDescriptorSet set ) {
		for ( auto& w : writes )
			w.dstSet = set;
		if ( !writes.empty() ) vkUpdateDescriptorSets( device, uint32_t( writes.size() ), writes.data(), 0, nullptr );
	}
};

struct descriptorAllocator_t {
	struct poolSizeRatio_t {
		VkDescriptorType type;
		float ratio;
	};

	std::vector< poolSizeRatio_t > ratios;
	std::vector< VkDescriptorPool > fullPools;
	std::vector< VkDescriptorPool > readyPools;
	uint32_t setsPerPool = 0;

	void init( VkDevice device, uint32_t initialSets, std::span< poolSizeRatio_t > poolRatios ) {
		ratios.assign( poolRatios.begin(), poolRatios.end() );
		readyPools.push_back( createPool( device, initialSets, poolRatios ) );
		setsPerPool = uint32_t( initialSets * 1.5f );
	}

	void clearPools( VkDevice device ) {
		for ( auto p : readyPools )
			vkResetDescriptorPool( device, p, 0 );
		for ( auto p : fullPools ) {
			vkResetDescriptorPool( device, p, 0 );
			readyPools.push_back( p );
		}
		fullPools.clear();
	}

	void destroyPools( VkDevice device ) {
		for ( auto p : readyPools )
			vkDestroyDescriptorPool( device, p, nullptr );
		for ( auto p : fullPools )
			vkDestroyDescriptorPool( device, p, nullptr );
		readyPools.clear();
		fullPools.clear();
	}

	VkDescriptorSet allocate( VkDevice device, VkDescriptorSetLayout layout, void* pNext = nullptr ) {
		VkDescriptorPool pool		 = getPool( device );
		VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, pNext, pool, 1, &layout };
		VkDescriptorSet ds		 = VK_NULL_HANDLE;
		VkResult res			 = vkAllocateDescriptorSets( device, &info, &ds );
		if ( res == VK_ERROR_OUT_OF_POOL_MEMORY || res == VK_ERROR_FRAGMENTED_POOL ) {
			fullPools.push_back( pool );
			pool		    = getPool( device );
			info.descriptorPool = pool;
			VK_CHECK( vkAllocateDescriptorSets( device, &info, &ds ) );
		} else {
			VK_CHECK( res );
		}
		readyPools.push_back( pool );
		return ( ds );
	}

private:
	VkDescriptorPool getPool( VkDevice device ) {
		if ( !readyPools.empty() ) {
			VkDescriptorPool p = readyPools.back();
			readyPools.pop_back();
			return ( p );
		}
		VkDescriptorPool p = createPool( device, setsPerPool, ratios );
		setsPerPool	   = std::min( uint32_t( setsPerPool * 1.5f ), 4092u );
		return ( p );
	}

	VkDescriptorPool createPool( VkDevice device, uint32_t setCount, std::span< poolSizeRatio_t > poolRatios ) {
		std::vector< VkDescriptorPoolSize > sizes;
		sizes.reserve( poolRatios.size() );
		for ( const auto& r : poolRatios )
			sizes.push_back( { r.type, uint32_t( r.ratio * setCount ) } );
		VkDescriptorPoolCreateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
		info.maxSets			= setCount;
		info.poolSizeCount		= uint32_t( sizes.size() );
		info.pPoolSizes			= sizes.data();
		VkDescriptorPool pool		= VK_NULL_HANDLE;
		VK_CHECK( vkCreateDescriptorPool( device, &info, nullptr, &pool ) );
		return ( pool );
	}
};

#endif
