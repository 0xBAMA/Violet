// =============================================================================
// gpuNeuralNet.h - Vulkan Compute Shader Mini-Batch Trainer & Weight Sync
// =============================================================================
#ifndef GPUNEURALNET_H
#define GPUNEURALNET_H

#include "cpuNeuralNet.h"
#include "vk/pipelineManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

struct gpuMlpMeta_t {
	uint32_t numLayers	= 0;
	uint32_t batchSize	= 0;
	uint32_t startCursor	= 0;
	uint32_t datasetSize	= 0;
	uint32_t actType	= 0;
	uint32_t totalWeights	= 0;
	uint32_t totalBiases	= 0;
	uint32_t totalNodes	= 0;
	float dropoutRate	= 0.0f;
	uint32_t augmentEnabled = 1u;
	float pad1 = 0.0f, pad2 = 0.0f;
	uint32_t inSizes[ 16 ]{};
	uint32_t outSizes[ 16 ]{};
	uint32_t wOffsets[ 16 ]{};
	uint32_t bOffsets[ 16 ]{};
	uint32_t aOffsets[ 16 ]{};
};

struct gpuOptParams_t {
	float learningRate = 0.001f;
	float momentum	   = 0.90f;
	float weightDecay  = 0.0001f;
	float adamAlpha	   = 0.001f;
	float beta1	   = 0.90f;
	float beta2	   = 0.999f;
	float pad0	   = 0.0f;
	float pad1	   = 0.0f;
};

struct gpuEsMeta_t {
	uint32_t numLayers     = 0;
	uint32_t testCount     = 0;
	uint32_t numCandidates = 0;
	uint32_t actType       = 0;
	uint32_t baseSeed      = 0;
	float jitterStd	       = 0.006f;
	uint32_t totalWeights  = 0;
	uint32_t totalBiases   = 0;
	uint32_t totalNodes    = 0;
	uint32_t testOffset    = 0;
	uint32_t inSizes[ 16 ]{};
	uint32_t outSizes[ 16 ]{};
	uint32_t wOffsets[ 16 ]{};
	uint32_t bOffsets[ 16 ]{};
	uint32_t aOffsets[ 16 ]{};
};

struct gpuNeuralNet_t {
	allocatedBuffer_t testPixelsBuf{};
	allocatedBuffer_t testLabelsBuf{};
	allocatedBuffer_t esResultsBuf{};
	allocatedBuffer_t esMetaBuf{};
	allocatedBuffer_t esActsBuf{};
	size_t esResultsCap	     = 0;
	size_t esActsCap	     = 0;
	uint32_t testDatasetSize     = 0;
	vulkanContext_t* vkCtx	     = nullptr;
	pipelineManager_t* pipelines = nullptr;

	allocatedBuffer_t trainPixelsBuf{};
	allocatedBuffer_t trainLabelsBuf{};
	allocatedBuffer_t weightsBuf{};
	allocatedBuffer_t weightMomBuf{};
	allocatedBuffer_t weightVelBuf{};
	allocatedBuffer_t biasesBuf{};
	allocatedBuffer_t biasMomBuf{};
	allocatedBuffer_t biasVelBuf{};
	allocatedBuffer_t gradWBuf{};
	allocatedBuffer_t gradBBuf{};
	allocatedBuffer_t lossBuf{};
	allocatedBuffer_t metaBuf{};
	allocatedBuffer_t optBuf{};
	allocatedBuffer_t trainWorkBuf{};
	size_t trainWorkCap = 0;

	size_t weightsCap    = 0;
	size_t biasesCap     = 0;
	size_t gradWCap	     = 0;
	size_t gradBCap	     = 0;
	size_t lossCap	     = 0;
	uint32_t datasetSize = 0;
	bool weightsDirty    = true;
	bool gpuWeightsNewer = false;

	void init( vulkanContext_t* ctx, pipelineManager_t* pm, const mnistDataset_t& dataset ) {
		vkCtx	  = ctx;
		pipelines = pm;

		metaBuf =
		    vkCtx->createBuffer( sizeof( gpuMlpMeta_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_GpuMeta" );
		optBuf =
		    vkCtx->createBuffer( sizeof( gpuOptParams_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_GpuOpt" );
		esMetaBuf =
		    vkCtx->createBuffer( sizeof( gpuEsMeta_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_GpuEsMeta" );

		if ( dataset.loaded && !dataset.train.empty() ) {
			datasetSize	= uint32_t( dataset.train.size() );
			size_t pixBytes = size_t( datasetSize ) * 784u * sizeof( float );
			size_t lblBytes = size_t( datasetSize ) * sizeof( uint32_t );
			trainPixelsBuf =
			    vkCtx->createBuffer( pixBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_GpuTrainPixels" );
			trainLabelsBuf =
			    vkCtx->createBuffer( lblBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_GpuTrainLabels" );
			auto* dstPix = reinterpret_cast< float* >( trainPixelsBuf.info.pMappedData );
			auto* dstLbl = reinterpret_cast< uint32_t* >( trainLabelsBuf.info.pMappedData );
			for ( uint32_t i = 0; i < datasetSize; ++i ) {
				std::memcpy( dstPix + size_t( i ) * 784u, dataset.train[ i ].pixels.data(), 784u * sizeof( float ) );
				dstLbl[ i ] = uint32_t( dataset.train[ i ].label );
			}
		}

		if ( dataset.loaded && !dataset.test.empty() ) {
			testDatasetSize	 = uint32_t( dataset.test.size() );
			size_t tPixBytes = size_t( testDatasetSize ) * 784u * sizeof( float );
			size_t tLblBytes = size_t( testDatasetSize ) * sizeof( uint32_t );
			testPixelsBuf =
			    vkCtx->createBuffer( tPixBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_GpuTestPixels" );
			testLabelsBuf =
			    vkCtx->createBuffer( tLblBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_GpuTestLabels" );
			auto* dstTPix = reinterpret_cast< float* >( testPixelsBuf.info.pMappedData );
			auto* dstTLbl = reinterpret_cast< uint32_t* >( testLabelsBuf.info.pMappedData );
			for ( uint32_t i = 0; i < testDatasetSize; ++i ) {
				std::memcpy( dstTPix + size_t( i ) * 784u, dataset.test[ i ].pixels.data(), 784u * sizeof( float ) );
				dstTLbl[ i ] = uint32_t( dataset.test[ i ].label );
			}
		}

		computeConfig_t trainCfg{};
		trainCfg.name	     = "Mnist_GpuTrainBatch";
		trainCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/MnistViz/shaders/mlpTrain.comp";
		trainCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( trainPixelsBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( trainLabelsBuf.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( weightsBuf.buffer ); } },
		    { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( biasesBuf.buffer ); } },
		    { 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gradWBuf.buffer ); } },
		    { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gradBBuf.buffer ); } },
		    { 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( lossBuf.buffer ); } },
		    { 7, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( metaBuf.buffer ); } },
		    { 8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( trainWorkBuf.buffer ); } } };
		VkBufferMemoryBarrier2 bTrain{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
		bTrain.srcStageMask	= VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		bTrain.srcAccessMask	= VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
		bTrain.dstStageMask	= VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
		bTrain.dstAccessMask	= VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
		bTrain.size		= VK_WHOLE_SIZE;
		trainCfg.bufferBarriers = { bTrain, bTrain };
		pipelines->add( trainCfg );

		computeConfig_t redCfg{};
		redCfg.name	   = "Mnist_GpuReduceUpdate";
		redCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/MnistViz/shaders/mlpReduce.comp";
		redCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( weightsBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( weightMomBuf.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( weightVelBuf.buffer ); } },
		    { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gradWBuf.buffer ); } },
		    { 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( biasesBuf.buffer ); } },
		    { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( biasMomBuf.buffer ); } },
		    { 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( biasVelBuf.buffer ); } },
		    { 7, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( gradBBuf.buffer ); } },
		    { 8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( optBuf.buffer ); } } };
		pipelines->add( redCfg );

		computeConfig_t esCfg{};
		esCfg.name	  = "Mnist_GpuEsEval";
		esCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/MnistViz/shaders/mlpEsEval.comp";
		esCfg.descriptors = {
		    { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( testPixelsBuf.buffer ); } },
		    { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( testLabelsBuf.buffer ); } },
		    { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( weightsBuf.buffer ); } },
		    { 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( biasesBuf.buffer ); } },
		    { 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( esResultsBuf.buffer ); } },
		    { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( esMetaBuf.buffer ); } },
		    { 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_WHOLE_SIZE, 0, [ this ]() { return resource_t( esActsBuf.buffer ); } } };
		pipelines->add( esCfg );
	}

	void ensureBuf( allocatedBuffer_t& buf, size_t& cap, size_t reqBytes, const char* name ) {
		if ( reqBytes <= cap && buf.buffer != VK_NULL_HANDLE ) return;
		size_t nc = std::max< size_t >( 4096u, cap );
		while ( nc < reqBytes )
			nc *= 2u;
		if ( buf.buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( buf );
		buf = vkCtx->createBuffer( nc, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, name );
		cap = nc;
	}

	void uploadFromCpu( const cpuNeuralNet_t& cpu ) {
		size_t wTot = 0, bTot = 0;
		for ( const auto& l : cpu.layers ) {
			wTot += l.weights.size();
			bTot += l.biases.size();
		}
		if ( wTot == 0 || bTot == 0 ) return;

		size_t wBytes = wTot * sizeof( float );
		size_t bBytes = bTot * sizeof( float );
		ensureBuf( weightsBuf, weightsCap, wBytes, "Mnist_GpuW" );
		ensureBuf( weightMomBuf, weightsCap, wBytes, "Mnist_GpuWM" );
		ensureBuf( weightVelBuf, weightsCap, wBytes, "Mnist_GpuWV" );
		ensureBuf( biasesBuf, biasesCap, bBytes, "Mnist_GpuB" );
		ensureBuf( biasMomBuf, biasesCap, bBytes, "Mnist_GpuBM" );
		ensureBuf( biasVelBuf, biasesCap, bBytes, "Mnist_GpuBV" );
		size_t wOff = 0, bOff = 0;
		for ( const auto& l : cpu.layers ) {
			std::memcpy( reinterpret_cast< float* >( weightsBuf.info.pMappedData ) + wOff, l.weights.data(),
				     l.weights.size() * sizeof( float ) );
			std::memcpy( reinterpret_cast< float* >( weightMomBuf.info.pMappedData ) + wOff, l.weightMomentum.data(),
				     l.weightMomentum.size() * sizeof( float ) );
			std::memcpy( reinterpret_cast< float* >( weightVelBuf.info.pMappedData ) + wOff, l.weightVel.data(),
				     l.weightVel.size() * sizeof( float ) );
			wOff += l.weights.size();
			std::memcpy( reinterpret_cast< float* >( biasesBuf.info.pMappedData ) + bOff, l.biases.data(),
				     l.biases.size() * sizeof( float ) );
			std::memcpy( reinterpret_cast< float* >( biasMomBuf.info.pMappedData ) + bOff, l.biasMomentum.data(),
				     l.biasMomentum.size() * sizeof( float ) );
			std::memcpy( reinterpret_cast< float* >( biasVelBuf.info.pMappedData ) + bOff, l.biasVel.data(),
				     l.biasVel.size() * sizeof( float ) );
			bOff += l.biases.size();
		}
		weightsDirty	= false;
		gpuWeightsNewer = false;
	}
	void syncBackToCpu( cpuNeuralNet_t& cpu ) {
		if ( !gpuWeightsNewer || weightsBuf.buffer == VK_NULL_HANDLE ) return;
		vkDeviceWaitIdle( vkCtx->device );
		size_t wOff = 0, bOff = 0;
		for ( auto& l : cpu.layers ) {
			std::memcpy( l.weights.data(), reinterpret_cast< const float* >( weightsBuf.info.pMappedData ) + wOff,
				     l.weights.size() * sizeof( float ) );
			std::memcpy( l.weightMomentum.data(), reinterpret_cast< const float* >( weightMomBuf.info.pMappedData ) + wOff,
				     l.weightMomentum.size() * sizeof( float ) );
			std::memcpy( l.weightVel.data(), reinterpret_cast< const float* >( weightVelBuf.info.pMappedData ) + wOff,
				     l.weightVel.size() * sizeof( float ) );
			wOff += l.weights.size();
			std::memcpy( l.biases.data(), reinterpret_cast< const float* >( biasesBuf.info.pMappedData ) + bOff,
				     l.biases.size() * sizeof( float ) );
			std::memcpy( l.biasMomentum.data(), reinterpret_cast< const float* >( biasMomBuf.info.pMappedData ) + bOff,
				     l.biasMomentum.size() * sizeof( float ) );
			std::memcpy( l.biasVel.data(), reinterpret_cast< const float* >( biasVelBuf.info.pMappedData ) + bOff,
				     l.biasVel.size() * sizeof( float ) );
			bOff += l.biases.size();
		}
		gpuWeightsNewer = false;
	}
	bool pendingDispatch	 = false;
	uint32_t pendingBatch	 = 0;
	uint32_t pendingWeights	 = 0;
	uint32_t pendingBiases	 = 0;
	uint32_t pendingOptFlags = 0;
	uint32_t pendingSeed	 = 0;
	float readLastBatchLoss() const {
		if ( pendingBatch == 0 || lossBuf.buffer == VK_NULL_HANDLE ) return 0.0f;
		const auto* lPtr = reinterpret_cast< const float* >( lossBuf.info.pMappedData );
		float lSum	 = 0.0f;
		for ( uint32_t i = 0; i < pendingBatch; ++i )
			lSum += lPtr[ i ];
		return ( lSum / float( pendingBatch ) );
	}
	bool prepareBatch( cpuNeuralNet_t& cpu, size_t startCursor, size_t batchSize, uint32_t seed ) {
		if ( datasetSize == 0 || batchSize == 0 || cpu.layers.empty() || cpu.layers.size() > 16 ) return false;
		if ( weightsDirty ) uploadFromCpu( cpu );
		gpuMlpMeta_t meta{};
		meta.numLayers = uint32_t( cpu.layers.size() );
		uint32_t wOff = 0, bOff = 0, aOff = 0;
		for ( size_t l = 0; l < cpu.layers.size(); ++l ) {
			meta.inSizes[ l ]  = cpu.layers[ l ].inputSize;
			meta.outSizes[ l ] = cpu.layers[ l ].outputSize;
			meta.wOffsets[ l ] = wOff;
			meta.bOffsets[ l ] = bOff;
			meta.aOffsets[ l ] = aOff;
			wOff += uint32_t( cpu.layers[ l ].weights.size() );
			bOff += uint32_t( cpu.layers[ l ].biases.size() );
			aOff += cpu.layers[ l ].outputSize;
		}
		if ( wOff == 0 ) return false;
		// Cap gradWBuf to <= 256 MB so 4.61M-param models never hit VK_ERROR_OUT_OF_DEVICE_MEMORY
		size_t maxSafeBatch = std::min< size_t >( 256u, ( 256ull * 1024ull * 1024ull ) / ( size_t( wOff ) * sizeof( float ) ) );
		if ( maxSafeBatch < 8u ) return false; // Fall back to 16-thread AVX2 CPU for giant models

		meta.batchSize	    = uint32_t( std::min< size_t >( batchSize, maxSafeBatch ) );
		meta.startCursor    = uint32_t( startCursor % datasetSize );
		meta.datasetSize    = datasetSize;
		meta.actType	    = uint32_t( cpu.hiddenAct );
		meta.dropoutRate    = cpu.dropoutRate;
		meta.augmentEnabled = cpu.augmentData ? 1u : 0u;
		meta.totalWeights   = wOff;
		meta.totalBiases    = bOff;
		meta.totalNodes	    = aOff;

		ensureBuf( gradWBuf, gradWCap, size_t( meta.batchSize ) * size_t( wOff ) * sizeof( float ), "Mnist_GpuGradW" );
		ensureBuf( gradBBuf, gradBCap, size_t( meta.batchSize ) * size_t( bOff ) * sizeof( float ), "Mnist_GpuGradB" );
		ensureBuf( lossBuf, lossCap, size_t( meta.batchSize ) * sizeof( float ), "Mnist_GpuLoss" );
		ensureBuf( trainWorkBuf, trainWorkCap, size_t( meta.batchSize ) * size_t( aOff ) * 3u * sizeof( float ), "Mnist_GpuTrainWork" );
		std::memcpy( metaBuf.info.pMappedData, &meta, sizeof( meta ) );
		cpu.adamStep++;
		gpuOptParams_t opt{};
		opt.learningRate = cpu.learningRate;
		opt.momentum	 = cpu.momentum;
		opt.weightDecay	 = cpu.weightDecay;
		opt.beta1	 = std::clamp( cpu.momentum, 0.5f, 0.99f );
		opt.beta2	 = 0.999f;
		float bc1	 = 1.0f - std::pow( opt.beta1, float( cpu.adamStep ) );
		float bc2	 = 1.0f - std::pow( opt.beta2, float( cpu.adamStep ) );
		opt.adamAlpha	 = cpu.learningRate * std::sqrt( bc2 ) / std::max( 1e-6f, bc1 );
		std::memcpy( optBuf.info.pMappedData, &opt, sizeof( opt ) );
		pendingBatch	= meta.batchSize;
		pendingWeights	= wOff;
		pendingBiases	= bOff;
		pendingOptFlags = uint32_t( cpu.optimizer );
		pendingSeed	= seed;
		pendingDispatch = true;
		return true;
	}
	void recordBatch( VkCommandBuffer cmd ) {
		if ( !pendingDispatch ) return;
		pendingDispatch = false;
		auto* tPipe	= pipelines->get( "Mnist_GpuTrainBatch" );
		auto* rPipe	= pipelines->get( "Mnist_GpuReduceUpdate" );
		if ( !tPipe || !rPipe ) return;
		if ( tPipe->bufferBarriers.size() >= 2 ) {
			tPipe->bufferBarriers[ 0 ].buffer = gradWBuf.buffer;
			tPipe->bufferBarriers[ 1 ].buffer = gradBBuf.buffer;
		}
		tPipe->computeCfg.dispatch = [ n = pendingBatch ]( VkCommandBuffer c ) { vkCmdDispatch( c, n, 1, 1 ); };
		tPipe->invoke( cmd, vkCtx->device, vkCtx->currentFrame().descriptors, pendingSeed, 0u );
		uint32_t maxElems	    = std::max( pendingWeights, pendingBiases );
		uint32_t groups		    = ( maxElems + 255u ) / 256u;
		rPipe->pushConstants.param0 = pendingBiases;
		rPipe->pushConstants.param1 = pendingOptFlags;
		rPipe->computeCfg.dispatch  = [ groups ]( VkCommandBuffer c ) { vkCmdDispatch( c, groups, 1, 1 ); };
		rPipe->invoke( cmd, vkCtx->device, vkCtx->currentFrame().descriptors, pendingBatch, pendingWeights );
		gpuWeightsNewer = true;
	}
	static void applyDeterministicEsJitter( cpuNeuralNet_t& cpu, uint32_t candSeed, float jitterStd ) {
		auto pcg = []( uint32_t& st ) -> uint32_t {
			st	      = st * 747796405u + 2891336453u;
			uint32_t word = ( ( st >> ( ( st >> 28u ) + 4u ) ) ^ st ) * 277803737u;
			return ( word >> 22u ) ^ word;
		};
		auto randNorm = [ & ]( uint32_t elemIdx, float sd ) -> float {
			uint32_t st = candSeed ^ ( elemIdx * 1664525u + 1013904223u );
			float u1    = std::max( 1e-6f, float( pcg( st ) ) / 4294967296.0f );
			float u2    = float( pcg( st ) ) / 4294967296.0f;
			return std::sqrt( -2.0f * std::log( u1 ) ) * std::cos( 6.2831853f * u2 ) * sd;
		};
		uint32_t wTot = 0;
		for ( const auto& l : cpu.layers )
			wTot += uint32_t( l.weights.size() );
		uint32_t wOff = 0, bOff = 0;
		for ( auto& l : cpu.layers ) {
			for ( size_t i = 0; i < l.weights.size(); ++i )
				l.weights[ i ] += randNorm( wOff + uint32_t( i ), jitterStd );
			for ( size_t i = 0; i < l.biases.size(); ++i )
				l.biases[ i ] += randNorm( wTot + bOff + uint32_t( i ), jitterStd * 0.25f );
			std::fill( l.weightMomentum.begin(), l.weightMomentum.end(), 0.0f );
			std::fill( l.biasMomentum.begin(), l.biasMomentum.end(), 0.0f );
			wOff += uint32_t( l.weights.size() );
			bOff += uint32_t( l.biases.size() );
		}
	}
	cpuNeuralNet_t::esResult_t esSearchGpu( cpuNeuralNet_t& cpu, size_t startOffset, size_t sliceCount, int numCandidates, float jitterStd,
						uint32_t baseSeed ) {
		cpuNeuralNet_t::esResult_t best{};
		if ( testDatasetSize == 0 || cpu.layers.empty() || cpu.layers.size() > 16 || numCandidates <= 0 ) return best;
		uint32_t safeOff = uint32_t( startOffset % testDatasetSize );
		uint32_t aOff = 0, wOff = 0, bOff = 0;
		gpuEsMeta_t meta{};
		meta.numLayers	   = uint32_t( cpu.layers.size() );
		meta.testOffset	   = safeOff;
		meta.testCount	   = uint32_t( std::min< size_t >( sliceCount, testDatasetSize - safeOff ) );
		meta.numCandidates = uint32_t( numCandidates );
		meta.actType	   = uint32_t( cpu.hiddenAct );
		meta.baseSeed	   = baseSeed;
		meta.jitterStd	   = jitterStd;
		for ( size_t l = 0; l < cpu.layers.size(); ++l ) {
			meta.inSizes[ l ]  = cpu.layers[ l ].inputSize;
			meta.outSizes[ l ] = cpu.layers[ l ].outputSize;
			meta.wOffsets[ l ] = wOff;
			meta.bOffsets[ l ] = bOff;
			meta.aOffsets[ l ] = aOff;
			wOff += uint32_t( cpu.layers[ l ].weights.size() );
			bOff += uint32_t( cpu.layers[ l ].biases.size() );
			aOff += cpu.layers[ l ].outputSize;
		}
		meta.totalWeights = wOff;
		meta.totalBiases  = bOff;
		meta.totalNodes	  = aOff;
		if ( safeOff == 0u ) uploadFromCpu( cpu );
		ensureBuf( esResultsBuf, esResultsCap, size_t( meta.numCandidates ) * sizeof( uint32_t ) * 2u, "Mnist_GpuEsResults" );
		ensureBuf( esActsBuf, esActsCap, size_t( meta.numCandidates ) * size_t( aOff ) * sizeof( float ), "Mnist_GpuEsActs" );
		std::memcpy( esMetaBuf.info.pMappedData, &meta, sizeof( meta ) );
		auto* esPipe = pipelines->get( "Mnist_GpuEsEval" );
		if ( !esPipe ) return best;
		vkCtx->immediateSubmit( [ & ]( VkCommandBuffer cmd ) {
			esPipe->computeCfg.dispatch = [ n = meta.numCandidates ]( VkCommandBuffer c ) { vkCmdDispatch( c, n, 1, 1 ); };
			esPipe->invoke( cmd, vkCtx->device, vkCtx->currentFrame().descriptors, baseSeed, safeOff );
		} );
		const auto* resPtr = reinterpret_cast< const uint32_t* >( esResultsBuf.info.pMappedData );
		for ( uint32_t c = 0; c < meta.numCandidates; ++c ) {
			uint32_t hits  = resPtr[ c * 2u ];
			uint32_t lBits = resPtr[ c * 2u + 1u ];
			float lossSum  = 0.0f;
			std::memcpy( &lossSum, &lBits, sizeof( float ) );
			float avgL	  = lossSum / float( meta.testCount );
			uint32_t candSeed = baseSeed ^ ( ( c + 1u ) * 747796405u + 2891336453u );
			if ( best.bestSeed == 0u || hits > best.bestHits || ( hits == best.bestHits && avgL < best.bestLoss ) ) {
				best = { candSeed, hits, avgL };
			}
		}
		return best;
	}
	void shutdown() {
		if ( !vkCtx ) return;
		for ( auto* b : { &trainPixelsBuf, &trainLabelsBuf, &weightsBuf, &weightMomBuf, &weightVelBuf, &biasesBuf, &biasMomBuf, &biasVelBuf,
				  &gradWBuf, &gradBBuf, &lossBuf, &metaBuf, &optBuf, &testPixelsBuf, &testLabelsBuf, &esResultsBuf, &esMetaBuf,
				  &esActsBuf, &trainWorkBuf } ) {
			if ( b->buffer != VK_NULL_HANDLE ) {
				vkCtx->destroyBuffer( *b );
				*b = {};
			}
		}
	}
};
#endif