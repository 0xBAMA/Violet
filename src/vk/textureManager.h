#ifndef TEXTUREMANAGER_H
#define TEXTUREMANAGER_H

#include "../image.h"
#include "bindlessRegistry.h"
#include "vulkanContext.h"
#include <cstdint>
#include <string>
#include <unordered_map>

struct textureRecord_t {
	allocatedImage_t image;
	uint32_t sampledIndex = bindless::INVALID_HANDLE;
	uint32_t storageIndex = bindless::INVALID_HANDLE;
};

struct textureManager_t {
	vulkanContext_t* vkCtx	     = nullptr;
	bindlessRegistry_t* bindless = nullptr;
	std::unordered_map< std::string, textureRecord_t > textures;

	void init( vulkanContext_t* ctx, bindlessRegistry_t* reg ) {
		vkCtx	 = ctx;
		bindless = reg;
	}

	uint32_t uploadRGBA8( const std::string& name, const image4u_t& img, bool asStorage = false ) {
		if ( img.getWidth() == 0 || img.getHeight() == 0 ) return ( bindless::INVALID_HANDLE );
		remove( name );
		VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
		if ( asStorage ) usage |= VK_IMAGE_USAGE_STORAGE_BIT;

		textureRecord_t rec{};
		rec.image = vkCtx->createImage( { img.getWidth(), img.getHeight(), 1 }, VK_FORMAT_R8G8B8A8_UNORM, usage, name.c_str() );
		vkCtx->uploadImage( rec.image, img.data(), 4, false );
		rec.sampledIndex = bindless->registerSampledImage( rec.image.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		if ( asStorage ) {
			rec.storageIndex = bindless->registerStorageImage( rec.image.imageView[ 0 ], VK_IMAGE_LAYOUT_GENERAL );
		}
		textures[ name ] = rec;
		return ( rec.sampledIndex );
	}

	uint32_t loadPNG( const std::string& name, const std::string& path, bool asStorage = false ) {
		image4u_t img( path );
		return ( uploadRGBA8( name, img, asStorage ) );
	}

	uint32_t getSampledIndex( const std::string& name ) const {
		auto it = textures.find( name );
		return ( it != textures.end() ) ? it->second.sampledIndex : bindless::INVALID_HANDLE;
	}

	void remove( const std::string& name ) {
		auto it = textures.find( name );
		if ( it == textures.end() ) return;
		auto rec  = it->second;
		auto* ctx = vkCtx;
		auto* reg = bindless;
		ctx->currentFrame().deletionQueue.push( [ ctx, reg, rec ]() {
			if ( rec.sampledIndex != bindless::INVALID_HANDLE ) reg->unregisterSampledImage( rec.sampledIndex );
			if ( rec.storageIndex != bindless::INVALID_HANDLE ) reg->unregisterStorageImage( rec.storageIndex );
			ctx->destroyImage( rec.image );
		} );
		textures.erase( it );
	}

	void shutdown() {
		for ( auto& [ name, rec ] : textures ) {
			bindless->unregisterSampledImage( rec.sampledIndex );
			bindless->unregisterStorageImage( rec.storageIndex );
			vkCtx->destroyImage( rec.image );
		}
		textures.clear();
	}
};

#endif
