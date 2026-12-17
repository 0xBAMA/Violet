// =============================================================================
// cpuNeuralNet.h - Multi-Threaded Mini-Batch MLP, Activations & Momentum Backprop
// =============================================================================
#ifndef CPUNEURALNET_H
#define CPUNEURALNET_H

#include "mnistDataset.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <fmt/format.h>
#if defined( __AVX2__ ) || defined( _MSC_VER )
#include <immintrin.h>
#endif
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <random>
#include <span>
#include <sstream>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

enum class activationType_e : int { RELU = 0, LEAKY_RELU = 1, TANH = 2, SIGMOID = 3, GELU = 4 };
enum class optimizerType_e : int { SGD_MOMENTUM = 0, ADAMW = 1, NESTEROV = 2, RMSPROP = 3, LION = 4 };
inline const char* optimizerName( optimizerType_e opt ) {
	switch ( opt ) {
		case optimizerType_e::SGD_MOMENTUM:
			return "SGD+Mom";
		case optimizerType_e::ADAMW:
			return "AdamW";
		case optimizerType_e::NESTEROV:
			return "Nesterov";
		case optimizerType_e::RMSPROP:
			return "RMSprop";
		case optimizerType_e::LION:
			return "Lion";
		default:
			return "SGD+Mom";
	}
}

inline const char* activationName( activationType_e act ) {
	switch ( act ) {
		case activationType_e::RELU:
			return "ReLU";
		case activationType_e::LEAKY_RELU:
			return "LeakyReLU";
		case activationType_e::TANH:
			return "Tanh";
		case activationType_e::SIGMOID:
			return "Sigmoid";
		case activationType_e::GELU:
			return "GELU";
		default:
			return "ReLU";
	}
}

struct nnLayer_t {
	uint32_t inputSize  = 0;
	uint32_t outputSize = 0;
	std::vector< float > weights;
	std::vector< float > weightMomentum;
	std::vector< float > weightVel;
	std::vector< float > biases;
	std::vector< float > biasMomentum;
	std::vector< float > biasVel;

	void init( uint32_t inSize, uint32_t outSize, uint32_t seed = 1337u, bool useXavier = false ) {
		inputSize  = inSize;
		outputSize = outSize;
		size_t n   = size_t( inSize ) * size_t( outSize );
		weights.resize( n );
		weightMomentum.assign( n, 0.0f );
		weightVel.assign( n, 0.0f );
		biases.assign( outSize, 0.0f );
		biasMomentum.assign( outSize, 0.0f );
		biasVel.assign( outSize, 0.0f );

		float denom = useXavier ? float( std::max( 1u, inSize + outSize ) ) : float( std::max( 1u, inSize ) );
		float scale = std::sqrt( 2.0f / denom );
		std::mt19937 rng( seed );
		std::normal_distribution< float > dist( 0.0f, scale );
		for ( size_t i = 0; i < n; ++i ) {
			weights[ i ] = dist( rng );
		}
	}
};

struct threadScratch_t {
	std::vector< std::vector< float > > preActivations;
	std::vector< std::vector< float > > activations;
	std::vector< std::vector< float > > gradients;
	std::vector< std::vector< float > > gradWeights;
	std::vector< std::vector< float > > gradBiases;
	float lossAccum = 0.0f;

	uint32_t correctAccum = 0u;

	void configure( const std::vector< uint32_t >& topology ) {
		size_t count = ( topology.size() >= 2 ) ? ( topology.size() - 1 ) : 0;
		preActivations.resize( count );
		activations.resize( count );
		gradients.resize( count );
		gradWeights.resize( count );
		gradBiases.resize( count );
		for ( size_t i = 0; i < count; ++i ) {
			uint32_t inDim	= topology[ i ];
			uint32_t outDim = topology[ i + 1 ];
			preActivations[ i ].assign( outDim, 0.0f );
			activations[ i ].assign( outDim, 0.0f );
			gradients[ i ].assign( outDim, 0.0f );
			gradWeights[ i ].assign( size_t( inDim ) * size_t( outDim ), 0.0f );
			gradBiases[ i ].assign( outDim, 0.0f );
		}
		lossAccum    = 0.0f;
		correctAccum = 0u;
	}

	void zeroGrads() {
		for ( auto& gw : gradWeights )
			std::fill( gw.begin(), gw.end(), 0.0f );
		for ( auto& gb : gradBiases )
			std::fill( gb.begin(), gb.end(), 0.0f );
		lossAccum    = 0.0f;
		correctAccum = 0u;
	}
};

struct cpuNeuralNet_t {
	float dropoutRate	   = 0.0f;
	float labelSmoothing	   = 0.05f;
	bool augmentData	   = true;
	optimizerType_e optimizer  = optimizerType_e::SGD_MOMENTUM;
	uint64_t adamStep	   = 0;
	float learningRate	   = 0.005f;
	float momentum		   = 0.90f;
	float weightDecay	   = 0.0001f;
	activationType_e hiddenAct = activationType_e::RELU;
	uint32_t workerCount	   = 4u;

	std::vector< uint32_t > topology = { 784u, 256u, 10u };
	std::vector< nnLayer_t > layers;
	std::vector< std::vector< float > > preActivations;
	std::vector< std::vector< float > > activations;

	std::vector< threadScratch_t > threadScratch;
	std::vector< std::jthread > workers;
	std::mutex poolMtx;
	std::condition_variable cvStart;
	std::condition_variable cvDone;
	uint64_t jobGeneration		= 0;
	uint32_t activeJobWorkers	= 0;
	uint32_t completedJobWorkers	= 0;
	const mnistSample_t* jobSamples = nullptr;
	const uint32_t* jobIndices	= nullptr;
	size_t jobDatasetSize		= 0;
	size_t jobStartCursor		= 0;
	size_t jobBatchCount		= 0;
	bool jobEvalMode		= false;

	cpuNeuralNet_t() {
		uint32_t hw = std::thread::hardware_concurrency();
		workerCount = ( hw > 1u ) ? std::min( 16u, hw ) : 1u;
	}

	~cpuNeuralNet_t() { shutdownPool(); }

	void shutdownPool() {
		for ( auto& w : workers )
			w.request_stop();
		{
			std::lock_guard lk( poolMtx );
			jobGeneration++;
		}
		cvStart.notify_all();
		workers.clear();
	}

	void ensurePoolSize( uint32_t desiredThreads ) {
		uint32_t maxHw = std::max( 1u, std::thread::hardware_concurrency() );
		desiredThreads = std::clamp( desiredThreads, 1u, maxHw );
		if ( desiredThreads == workerCount && threadScratch.size() == desiredThreads &&
		     workers.size() == size_t( desiredThreads > 1 ? desiredThreads - 1 : 0 ) ) {
			return;
		}

		shutdownPool();
		workerCount = desiredThreads;
		threadScratch.resize( workerCount );
		for ( auto& ts : threadScratch )
			ts.configure( topology );

		uint32_t bgCount = ( workerCount > 1u ) ? ( workerCount - 1u ) : 0u;
		workers.reserve( bgCount );
		for ( uint32_t t = 1; t <= bgCount; ++t ) {
			workers.emplace_back( [ this, t ]( std::stop_token st ) {
				uint64_t seenGen = 0;
				while ( !st.stop_requested() ) {
					std::unique_lock lk( poolMtx );
					cvStart.wait( lk, [ & ]() { return st.stop_requested() || jobGeneration != seenGen; } );
					if ( st.stop_requested() ) break;
					seenGen = jobGeneration;
					if ( t >= activeJobWorkers ) continue;
					lk.unlock();

					runWorkerSlice( t, activeJobWorkers );

					lk.lock();
					completedJobWorkers++;
					if ( completedJobWorkers >= activeJobWorkers ) {
						cvDone.notify_one();
					}
				}
			} );
		}
	}

	static std::vector< uint32_t > parseTopology( const std::string& raw ) {
		std::string cleaned = raw;
		for ( char& c : cleaned ) {
			if ( c == ',' || c == '-' || c == '>' || c == ';' || c == ':' || c == '[' || c == ']' ) c = ' ';
		}
		std::stringstream ss( cleaned );
		std::vector< uint32_t > dims;
		int val = 0;
		while ( ss >> val ) {
			if ( val > 0 && val <= 8192 ) dims.push_back( uint32_t( val ) );
		}
		if ( dims.size() < 2 || dims.front() != 784u || dims.back() != 10u ) {
			return {};
		}
		return ( dims );
	}

	std::string topologyString() const {
		std::string out;
		for ( size_t i = 0; i < topology.size(); ++i ) {
			if ( i > 0 ) out += ", ";
			out += std::to_string( topology[ i ] );
		}
		return ( out );
	}

	void init( std::vector< uint32_t > dims = { 784u, 256u, 10u } ) {
		if ( dims.size() < 2 ) dims = { 784u, 256u, 10u };
		adamStep     = 0;
		topology     = std::move( dims );
		size_t count = topology.size() - 1;
		layers.resize( count );
		preActivations.resize( count );
		activations.resize( count );

		bool xavier = ( hiddenAct == activationType_e::TANH || hiddenAct == activationType_e::SIGMOID );
		for ( size_t i = 0; i < count; ++i ) {
			layers[ i ].init( topology[ i ], topology[ i + 1 ], uint32_t( 42u + i * 1337u ), xavier );
			preActivations[ i ].assign( topology[ i + 1 ], 0.0f );
			activations[ i ].assign( topology[ i + 1 ], 0.0f );
		}
		for ( auto& ts : threadScratch )
			ts.configure( topology );
		ensurePoolSize( workerCount );
	}

	static float evalActivation( float z, activationType_e type ) {
		switch ( type ) {
			case activationType_e::RELU:
				return std::max( 0.0f, z );
			case activationType_e::LEAKY_RELU:
				return ( z > 0.0f ) ? z : ( 0.05f * z );
			case activationType_e::TANH:
				return std::tanh( z );
			case activationType_e::SIGMOID:
				return 1.0f / ( 1.0f + std::exp( -std::clamp( z, -20.0f, 20.0f ) ) );
			case activationType_e::GELU: {
				float c = 0.7978845608f * ( z + 0.044715f * z * z * z );
				return 0.5f * z * ( 1.0f + std::tanh( std::clamp( c, -20.0f, 20.0f ) ) );
			}
			default:
				return std::max( 0.0f, z );
		}
	}

	static float evalActivationDeriv( float z, float a, activationType_e type ) {
		switch ( type ) {
			case activationType_e::RELU:
				return ( z > 0.0f ) ? 1.0f : 0.0f;
			case activationType_e::LEAKY_RELU:
				return ( z > 0.0f ) ? 1.0f : 0.05f;
			case activationType_e::TANH:
				return 1.0f - a * a;
			case activationType_e::SIGMOID:
				return a * ( 1.0f - a );
			case activationType_e::GELU: {
				float z2    = z * z;
				float u	    = std::clamp( 0.7978845608f * ( z + 0.044715f * z * z2 ), -20.0f, 20.0f );
				float th    = std::tanh( u );
				float sech2 = 1.0f - th * th;
				float du    = 0.7978845608f * ( 1.0f + 0.134145f * z2 );
				return 0.5f * ( 1.0f + th ) + 0.5f * z * sech2 * du;
			}
			default:
				return ( z > 0.0f ) ? 1.0f : 0.0f;
		}
	}

	static void forwardLinear( const nnLayer_t& layer, std::span< const float > input, std::span< float > preOut, std::span< float > actOut,
				   bool isHidden, activationType_e actType ) {
		std::copy( layer.biases.begin(), layer.biases.end(), preOut.begin() );
		const uint32_t outDim = layer.outputSize;
		float* dst	      = preOut.data();
		for ( uint32_t j = 0; j < layer.inputSize; ++j ) {
			const float x = input[ j ];
			if ( x == 0.0f ) continue;
			const float* wRow = &layer.weights[ size_t( j ) * outDim ];
			uint32_t i	  = 0;
#if defined( __AVX2__ )
			const __m256 vx = _mm256_set1_ps( x );
			for ( ; i + 8u <= outDim; i += 8u ) {
				__m256 acc = _mm256_loadu_ps( dst + i );
				__m256 wv  = _mm256_loadu_ps( wRow + i );
				acc	   = _mm256_fmadd_ps( vx, wv, acc );
				_mm256_storeu_ps( dst + i, acc );
			}
#endif
			for ( ; i < outDim; ++i ) {
				dst[ i ] += x * wRow[ i ];
			}
		}
		if ( isHidden ) {
			for ( uint32_t i = 0; i < outDim; ++i ) {
				actOut[ i ] = evalActivation( preOut[ i ], actType );
			}
		} else {
			std::copy( preOut.begin(), preOut.end(), actOut.begin() );
		}
	}

	static void softmax( std::span< float > logits ) {
		float maxVal = *std::max_element( logits.begin(), logits.end() );
		float sum    = 0.0f;
		for ( float& v : logits ) {
			v = std::exp( v - maxVal );
			sum += v;
		}
		float invSum = 1.0f / std::max( 1e-12f, sum );
		for ( float& v : logits ) {
			v *= invSum;
		}
	}

	static void accumulateBackward( const nnLayer_t& layer, std::span< const float > input, std::span< const float > outGrad,
					std::span< float > inGrad, std::span< float > gradW, std::span< float > gradB ) {
		const uint32_t outDim = layer.outputSize;
		const float* ogPtr    = outGrad.data();

		if ( !inGrad.empty() ) {
			for ( uint32_t j = 0; j < layer.inputSize; ++j ) {
				const float* wRow = &layer.weights[ size_t( j ) * outDim ];
				float acc	  = 0.0f;
				uint32_t i	  = 0;
#if defined( __AVX2__ )
				__m256 vsum = _mm256_setzero_ps();
				for ( ; i + 8u <= outDim; i += 8u ) {
					__m256 gv = _mm256_loadu_ps( ogPtr + i );
					__m256 wv = _mm256_loadu_ps( wRow + i );
					vsum	  = _mm256_fmadd_ps( gv, wv, vsum );
				}
				__m128 hi = _mm256_extractf128_ps( vsum, 1 );
				__m128 lo = _mm256_castps256_ps128( vsum );
				__m128 s4 = _mm_add_ps( lo, hi );
				__m128 s2 = _mm_add_ps( s4, _mm_movehl_ps( s4, s4 ) );
				__m128 s1 = _mm_add_ss( s2, _mm_shuffle_ps( s2, s2, 1 ) );
				acc	  = _mm_cvtss_f32( s1 );
#endif
				for ( ; i < outDim; ++i ) {
					acc += ogPtr[ i ] * wRow[ i ];
				}
				inGrad[ j ] = acc;
			}
		}

		for ( uint32_t j = 0; j < layer.inputSize; ++j ) {
			const float x = input[ j ];
			if ( x == 0.0f ) continue;
			float* gwRow = &gradW[ size_t( j ) * outDim ];
			uint32_t i   = 0;
#if defined( __AVX2__ )
			const __m256 vx = _mm256_set1_ps( x );
			for ( ; i + 8u <= outDim; i += 8u ) {
				__m256 gwv = _mm256_loadu_ps( gwRow + i );
				__m256 gv  = _mm256_loadu_ps( ogPtr + i );
				gwv	   = _mm256_fmadd_ps( gv, vx, gwv );
				_mm256_storeu_ps( gwRow + i, gwv );
			}
#endif
			for ( ; i < outDim; ++i ) {
				gwRow[ i ] += ogPtr[ i ] * x;
			}
		}

		for ( uint32_t i = 0; i < outDim; ++i ) {
			gradB[ i ] += ogPtr[ i ];
		}
	}

	static void sampleAugmentedPixels( const std::array< float, 28 * 28 >& src, float* dst, uint32_t& rng ) {
		auto nextF = [ & ]() -> float {
			rng ^= rng << 13;
			rng ^= rng >> 17;
			rng ^= rng << 5;
			return ( float( rng & 0xFFFFu ) / 65535.0f ) * 2.0f - 1.0f;
		};

		// 1. Generate random displacement field & smooth with separable 1D Gaussian kernel (Simard et al. 2003)
		float rawDx[ 28 * 28 ], rawDy[ 28 * 28 ];
		float tmpDx[ 28 * 28 ], tmpDy[ 28 * 28 ];
		float fieldX[ 28 * 28 ], fieldY[ 28 * 28 ];
		for ( int i = 0; i < 28 * 28; ++i ) {
			rawDx[ i ] = nextF();
			rawDy[ i ] = nextF();
		}

		// 7-tap Gaussian kernel (sigma ~ 3.5 pixels)
		static constexpr float kW[ 7 ] = { 0.070f, 0.131f, 0.190f, 0.218f, 0.190f, 0.131f, 0.070f };
		for ( int y = 0; y < 28; ++y ) {
			for ( int x = 0; x < 28; ++x ) {
				float sx = 0.0f, sy = 0.0f;
				for ( int k = -3; k <= 3; ++k ) {
					int ix = std::clamp( x + k, 0, 27 );
					sx += rawDx[ y * 28 + ix ] * kW[ k + 3 ];
					sy += rawDy[ y * 28 + ix ] * kW[ k + 3 ];
				}
				tmpDx[ y * 28 + x ] = sx;
				tmpDy[ y * 28 + x ] = sy;
			}
		}
		for ( int y = 0; y < 28; ++y ) {
			for ( int x = 0; x < 28; ++x ) {
				float sx = 0.0f, sy = 0.0f;
				for ( int k = -3; k <= 3; ++k ) {
					int iy = std::clamp( y + k, 0, 27 );
					sx += tmpDx[ iy * 28 + x ] * kW[ k + 3 ];
					sy += tmpDy[ iy * 28 + x ] * kW[ k + 3 ];
				}
				fieldX[ y * 28 + x ] = sx * 2.8f; // Calibrated elastic amplitude
				fieldY[ y * 28 + x ] = sy * 2.8f;
			}
		}

		// 2. Combine elastic warp with subtle affine shift & rotation
		float shiftX = nextF() * 1.25f;
		float shiftY = nextF() * 1.25f;
		float angle  = nextF() * 0.12f;
		float cosA   = std::cos( angle );
		float sinA   = std::sin( angle );

		for ( int y = 0; y < 28; ++y ) {
			float dy = float( y ) - 13.5f;
			for ( int x = 0; x < 28; ++x ) {
				float dx = float( x ) - 13.5f;
				float sx = 13.5f + dx * cosA - dy * sinA + shiftX + fieldX[ y * 28 + x ];
				float sy = 13.5f + dx * sinA + dy * cosA + shiftY + fieldY[ y * 28 + x ];
				int x0	 = int( std::floor( sx ) );
				int y0	 = int( std::floor( sy ) );
				float fx = sx - float( x0 );
				float fy = sy - float( y0 );
				auto at	 = [ & ]( int ix, int iy ) -> float {
					 return ( ix >= 0 && ix < 28 && iy >= 0 && iy < 28 ) ? src[ size_t( iy * 28 + ix ) ] : 0.0f;
				};
				float v0	  = std::lerp( at( x0, y0 ), at( x0 + 1, y0 ), fx );
				float v1	  = std::lerp( at( x0, y0 + 1 ), at( x0 + 1, y0 + 1 ), fx );
				dst[ y * 28 + x ] = std::lerp( v0, v1, fy );
			}
		}
	}

	void runWorkerSlice( uint32_t tid, uint32_t numWorkers ) {
		auto& ts = threadScratch[ tid ];
		if ( !jobEvalMode ) {
			ts.zeroGrads();
		} else {
			ts.correctAccum = 0u;
			ts.lossAccum	= 0.0f;
		}

		size_t start = ( jobBatchCount * size_t( tid ) ) / size_t( numWorkers );
		size_t end   = ( jobBatchCount * size_t( tid + 1 ) ) / size_t( numWorkers );
		size_t lastL = layers.size() - 1;

		for ( size_t k = start; k < end; ++k ) {
			size_t rawIdx		    = ( jobStartCursor + k ) % jobDatasetSize;
			const mnistSample_t& sample = jobSamples[ jobIndices ? jobIndices[ rawIdx ] : rawIdx ];
			uint32_t augSeed	    = uint32_t( ( rawIdx + 1u ) * 747796405u + adamStep * 2891336453u + tid * 1337u );
			std::array< float, 28 * 28 > augPix{};
			const float* inPix = sample.pixels.data();
			if ( !jobEvalMode && augmentData ) {
				sampleAugmentedPixels( sample.pixels, augPix.data(), augSeed );
				inPix = augPix.data();
			}

			for ( size_t l = 0; l < layers.size(); ++l ) {
				std::span< const float > in =
				    ( l == 0 ) ? std::span< const float >( inPix, 784u ) : std::span< const float >( ts.activations[ l - 1 ] );
				bool isHidden = ( l < lastL );
				forwardLinear( layers[ l ], in, ts.preActivations[ l ], ts.activations[ l ], isHidden, hiddenAct );
			}
			softmax( ts.activations[ lastL ] );

			auto& outProb = ts.activations[ lastL ];
			if ( jobEvalMode ) {
				uint8_t pred = uint8_t( std::distance( outProb.begin(), std::max_element( outProb.begin(), outProb.end() ) ) );
				if ( pred == sample.label ) ts.correctAccum++;
				ts.lossAccum += -std::log( std::max( 1e-10f, outProb[ sample.label ] ) );
				continue;
			}

			auto& outGrad = ts.gradients[ lastL ];
			for ( uint32_t i = 0; i < layers[ lastL ].outputSize; ++i ) {
				outGrad[ i ] = outProb[ i ] - ( i == sample.label ? 1.0f : 0.0f );
			}
			ts.lossAccum += -std::log( std::max( 1e-10f, outProb[ sample.label ] ) );

			for ( int l = int( lastL ); l >= 0; --l ) {
				std::span< const float > in =
				    ( l == 0 ) ? std::span< const float >( inPix, 784u ) : std::span< const float >( ts.activations[ l - 1 ] );
				std::span< float > prevGrad = ( l > 0 ) ? std::span< float >( ts.gradients[ l - 1 ] ) : std::span< float >{};
				accumulateBackward( layers[ l ], in, ts.gradients[ l ], prevGrad, ts.gradWeights[ l ], ts.gradBiases[ l ] );
				if ( l > 0 ) {
					const auto& prevPre = ts.preActivations[ l - 1 ];
					const auto& prevAct = ts.activations[ l - 1 ];
					for ( uint32_t i = 0; i < prevGrad.size(); ++i ) {
						prevGrad[ i ] =
						    ( dropoutRate > 0.001f && prevAct[ i ] == 0.0f )
							? 0.0f
							: ( prevGrad[ i ] * evalActivationDeriv( prevPre[ i ], prevAct[ i ], hiddenAct ) );
					}
				}
			}
		}
	}

	std::pair< uint32_t, float > evaluateParallel( std::span< const mnistSample_t > testSet, size_t startOffset = 0, size_t maxCount = 0 ) {
		if ( testSet.empty() || layers.empty() ) return { 0u, 0.0f };
		uint32_t activeThreads = std::min< uint32_t >( workerCount, uint32_t( testSet.size() ) );
		ensurePoolSize( workerCount );

		{
			std::lock_guard lk( poolMtx );
			jobSamples	    = testSet.data();
			jobIndices	    = nullptr;
			jobDatasetSize	    = testSet.size();
			jobStartCursor	    = 0;
			jobBatchCount	    = testSet.size();
			jobEvalMode	    = true;
			activeJobWorkers    = activeThreads;
			completedJobWorkers = 0;
			jobGeneration++;
		}
		if ( activeThreads > 1 ) {
			cvStart.notify_all();
		}

		runWorkerSlice( 0u, activeThreads );

		if ( activeThreads > 1 ) {
			std::unique_lock lk( poolMtx );
			completedJobWorkers++;
			while ( completedJobWorkers < activeThreads ) {
				cvDone.wait( lk );
			}
		}

		uint32_t totalCorrect = 0u;
		float totalLoss	      = 0.0f;
		for ( uint32_t t = 0; t < activeThreads; ++t ) {
			totalCorrect += threadScratch[ t ].correctAccum;
			totalLoss += threadScratch[ t ].lossAccum;
		}
		size_t denom = ( maxCount > 0 && maxCount < testSet.size() ) ? maxCount : testSet.size();
		return { totalCorrect, totalLoss / float( denom ) };
	}

	float trainBatch( std::span< const mnistSample_t > trainSet, size_t startCursor, size_t batchSize,
			  std::span< const uint32_t > indices = {} ) {
		if ( trainSet.empty() || batchSize == 0 || layers.empty() ) return 0.0f;
		uint32_t activeThreads = std::min< uint32_t >( workerCount, uint32_t( batchSize ) );
		ensurePoolSize( workerCount );

		{
			std::lock_guard lk( poolMtx );
			jobSamples	    = trainSet.data();
			jobDatasetSize	    = trainSet.size();
			jobStartCursor	    = startCursor;
			jobBatchCount	    = batchSize;
			jobEvalMode	    = false;
			activeJobWorkers    = activeThreads;
			completedJobWorkers = 0;
			jobGeneration++;
		}
		if ( activeThreads > 1 ) {
			cvStart.notify_all();
		}

		runWorkerSlice( 0u, activeThreads );

		if ( activeThreads > 1 ) {
			std::unique_lock lk( poolMtx );
			completedJobWorkers++;
			while ( completedJobWorkers < activeThreads ) {
				cvDone.wait( lk );
			}
		}

		float invBatch	= 1.0f / float( batchSize );
		float totalLoss = 0.0f;
		for ( uint32_t t = 0; t < activeThreads; ++t ) {
			totalLoss += threadScratch[ t ].lossAccum;
		}

		for ( size_t l = 0; l < layers.size(); ++l ) {
			auto& layer	= layers[ l ];
			size_t wCount	= layer.weights.size();
			uint32_t outDim = layer.outputSize;
			float* wPtr	= layer.weights.data();
			float* wmPtr	= layer.weightMomentum.data();

			size_t idx = 0;
#if defined( __AVX2__ )
			const __m256 vInvBatch = _mm256_set1_ps( invBatch );
			const __m256 vDecay    = _mm256_set1_ps( weightDecay );
			const __m256 vMom      = _mm256_set1_ps( momentum );
			const __m256 vLr       = _mm256_set1_ps( learningRate );

			for ( ; idx + 8 <= wCount; idx += 8 ) {
				__m256 vgSum = _mm256_setzero_ps();
				for ( uint32_t t = 0; t < activeThreads; ++t ) {
					vgSum = _mm256_add_ps( vgSum, _mm256_loadu_ps( threadScratch[ t ].gradWeights[ l ].data() + idx ) );
				}
				__m256 vw    = _mm256_loadu_ps( wPtr + idx );
				__m256 vwm   = _mm256_loadu_ps( wmPtr + idx );
				__m256 vgrad = _mm256_fmadd_ps( vgSum, vInvBatch, _mm256_mul_ps( vDecay, vw ) );
				vwm	     = _mm256_fmadd_ps( vMom, vwm, _mm256_mul_ps( vLr, vgrad ) );
				vw	     = _mm256_sub_ps( vw, vwm );
				_mm256_storeu_ps( wmPtr + idx, vwm );
				_mm256_storeu_ps( wPtr + idx, vw );
			}
#endif
			for ( ; idx < wCount; ++idx ) {
				float gSum = 0.0f;
				for ( uint32_t t = 0; t < activeThreads; ++t ) {
					gSum += threadScratch[ t ].gradWeights[ l ][ idx ];
				}
				float grad   = gSum * invBatch + weightDecay * wPtr[ idx ];
				wmPtr[ idx ] = momentum * wmPtr[ idx ] + learningRate * grad;
				wPtr[ idx ] -= wmPtr[ idx ];
			}

			for ( uint32_t i = 0; i < outDim; ++i ) {
				float bSum = 0.0f;
				for ( uint32_t t = 0; t < activeThreads; ++t ) {
					bSum += threadScratch[ t ].gradBiases[ l ][ i ];
				}
				float grad		= bSum * invBatch;
				layer.biasMomentum[ i ] = momentum * layer.biasMomentum[ i ] + learningRate * grad;
				layer.biases[ i ] -= layer.biasMomentum[ i ];
			}
		}

		return ( totalLoss * invBatch );
	}

	struct esResult_t {
		uint32_t bestSeed = 0u;
		uint32_t bestHits = 0u;
		float bestLoss	  = 1e9f;
	};

	esResult_t esSearchParallel( std::span< const mnistSample_t > testSet, size_t probeOffset, size_t probeCount, int numCandidates,
				     float jitterStd, uint32_t baseSeed ) {
		esResult_t best{};
		if ( testSet.empty() || layers.empty() || numCandidates <= 0 ) return best;

		size_t evalCount = std::min( probeCount, testSet.size() );
		size_t startOff	 = probeOffset % testSet.size();
		uint32_t numT	 = std::min< uint32_t >( workerCount, uint32_t( numCandidates ) );
		ensurePoolSize( workerCount );

		std::vector< esResult_t > threadBest( numT );
		std::vector< std::jthread > esWorkers;
		esWorkers.reserve( numT > 1 ? numT - 1 : 0 );

		auto workerFn = [ & ]( uint32_t tid ) {
			int cStart = ( numCandidates * int( tid ) ) / int( numT );
			int cEnd   = ( numCandidates * int( tid + 1 ) ) / int( numT );
			if ( cStart >= cEnd ) return;

			std::vector< nnLayer_t > localLayers = layers;
			std::vector< std::vector< float > > localPre( layers.size() );
			std::vector< std::vector< float > > localAct( layers.size() );
			for ( size_t l = 0; l < layers.size(); ++l ) {
				localPre[ l ].resize( layers[ l ].outputSize );
				localAct[ l ].resize( layers[ l ].outputSize );
			}

			size_t lastL = localLayers.size() - 1;
			esResult_t localBest{};

			for ( int c = cStart; c < cEnd; ++c ) {
				uint32_t candSeed = baseSeed ^ ( uint32_t( c + 1 ) * 747796405u + 2891336453u );
				std::mt19937 rng( candSeed );
				std::normal_distribution< float > dist( 0.0f, jitterStd );

				for ( size_t l = 0; l < localLayers.size(); ++l ) {
					const float* srcW = layers[ l ].weights.data();
					float* dstW	  = localLayers[ l ].weights.data();
					size_t wn	  = localLayers[ l ].weights.size();
					for ( size_t i = 0; i < wn; ++i )
						dstW[ i ] = srcW[ i ] + dist( rng );

					const float* srcB = layers[ l ].biases.data();
					float* dstB	  = localLayers[ l ].biases.data();
					size_t bn	  = localLayers[ l ].biases.size();
					for ( size_t i = 0; i < bn; ++i )
						dstB[ i ] = srcB[ i ] + dist( rng ) * 0.25f;
				}

				uint32_t hits = 0u;
				float lossSum = 0.0f;
				for ( size_t k = 0; k < evalCount; ++k ) {
					const auto& sample = testSet[ ( startOff + k ) % testSet.size() ];
					for ( size_t l = 0; l < localLayers.size(); ++l ) {
						std::span< const float > in = ( l == 0 ) ? std::span< const float >( sample.pixels )
											 : std::span< const float >( localAct[ l - 1 ] );
						forwardLinear( localLayers[ l ], in, localPre[ l ], localAct[ l ], l < lastL, hiddenAct );
					}
					softmax( localAct[ lastL ] );
					const auto& probs = localAct[ lastL ];
					uint8_t pred	  = uint8_t( std::distance( probs.begin(), std::max_element( probs.begin(), probs.end() ) ) );
					if ( pred == sample.label ) hits++;
					lossSum += -std::log( std::max( 1e-10f, probs[ sample.label ] ) );
				}
				float avgL = lossSum / float( evalCount );
				if ( localBest.bestSeed == 0u || hits > localBest.bestHits ||
				     ( hits == localBest.bestHits && avgL < localBest.bestLoss ) ) {
					localBest = { candSeed, hits, avgL };
				}
			}
			threadBest[ tid ] = localBest;
		};

		for ( uint32_t t = 1; t < numT; ++t ) {
			esWorkers.emplace_back( workerFn, t );
		}
		workerFn( 0u );
		esWorkers.clear();

		for ( uint32_t t = 0; t < numT; ++t ) {
			const auto& tb = threadBest[ t ];
			if ( tb.bestSeed == 0u ) continue;
			if ( best.bestSeed == 0u || tb.bestHits > best.bestHits || ( tb.bestHits == best.bestHits && tb.bestLoss < best.bestLoss ) ) {
				best = tb;
			}
		}
		return best;
	}

	struct netSnapshot_t {
		std::vector< uint32_t > topology;
		std::vector< nnLayer_t > layers;
		activationType_e hiddenAct = activationType_e::RELU;
		optimizerType_e optimizer  = optimizerType_e::SGD_MOMENTUM;
		float learningRate	   = 0.005f;
		float momentum		   = 0.90f;
		float weightDecay	   = 0.0001f;
		float dropoutRate	   = 0.0f;
	};

	netSnapshot_t saveSnapshot() const { return { topology, layers, hiddenAct, optimizer, learningRate, momentum, weightDecay, dropoutRate }; }

	void restoreSnapshot( const netSnapshot_t& s ) {
		hiddenAct    = s.hiddenAct;
		optimizer    = s.optimizer;
		learningRate = s.learningRate;
		momentum     = s.momentum;
		weightDecay  = s.weightDecay;
		dropoutRate  = s.dropoutRate;
		topology     = s.topology;
		layers	     = s.layers;
		size_t count = layers.size();
		preActivations.resize( count );
		activations.resize( count );
		for ( size_t i = 0; i < count; ++i ) {
			preActivations[ i ].assign( layers[ i ].outputSize, 0.0f );
			activations[ i ].assign( layers[ i ].outputSize, 0.0f );
		}
		for ( auto& ts : threadScratch )
			ts.configure( topology );
	}

	std::span< const float > outputProbs() const { return ( activations.back() ); }
	uint8_t predict( std::span< const float > pixels ) {
		for ( size_t l = 0; l < layers.size(); ++l ) {
			std::span< const float > in = ( l == 0 ) ? pixels : std::span< const float >( activations[ l - 1 ] );
			bool isHidden		    = ( l + 1 < layers.size() );
			forwardLinear( layers[ l ], in, preActivations[ l ], activations[ l ], isHidden, hiddenAct );
		}
		softmax( activations.back() );
		const auto& probs = activations.back();
		return uint8_t( std::distance( probs.begin(), std::max_element( probs.begin(), probs.end() ) ) );
	}
	void perturbWeights( float noiseStdDev, uint32_t seed = 0u ) {
		if ( noiseStdDev <= 0.0f ) return;
		if ( seed == 0u ) seed = std::random_device{}();
		std::mt19937 rng( seed );
		std::normal_distribution< float > dist( 0.0f, noiseStdDev );
		for ( auto& layer : layers ) {
			for ( float& w : layer.weights )
				w += dist( rng );
			for ( float& b : layer.biases )
				b += dist( rng ) * 0.25f;
			std::fill( layer.weightMomentum.begin(), layer.weightMomentum.end(), 0.0f );
			std::fill( layer.biasMomentum.begin(), layer.biasMomentum.end(), 0.0f );
		}
	}

	void appendYamlWeights( std::string& out, const std::string& indent ) const {
		out += indent + "topology: [" + topologyString() + "]\n";
		out += indent + "activation: " + std::to_string( int( hiddenAct ) ) + "\n";
		out += indent + "layers:\n";
		for ( size_t l = 0; l < layers.size(); ++l ) {
			out += indent + "  - weights: [";
			for ( size_t i = 0; i < layers[ l ].weights.size(); ++i ) {
				if ( i > 0 ) out += ", ";
				out += std::to_string( layers[ l ].weights[ i ] );
			}
			out += "]\n" + indent + "    biases: [";
			for ( size_t i = 0; i < layers[ l ].biases.size(); ++i ) {
				if ( i > 0 ) out += ", ";
				out += std::to_string( layers[ l ].biases[ i ] );
			}
			out += "]\n";
		}
	}
	bool addNeuronToLayer( size_t hiddenIdx, std::mt19937& rng, int strategy = -1, std::string* outDesc = nullptr ) {
		// hiddenIdx is in [0 .. layers.size() - 2] (between layers[hiddenIdx] and layers[hiddenIdx + 1])
		if ( hiddenIdx + 1 >= layers.size() || topology[ hiddenIdx + 1 ] >= 2048u ) return ( false );
		auto& inL	= layers[ hiddenIdx ];
		auto& outL	= layers[ hiddenIdx + 1 ];
		uint32_t oldDim = inL.outputSize;
		uint32_t newDim = oldDim + 1u;

		int maxMode = ( inL.inputSize == 784u ) ? 3 : 2;
		int mode    = ( strategy >= 0 && strategy <= maxMode ) ? strategy : std::uniform_int_distribution< int >( 0, maxMode )( rng );
		if ( mode == 2 && inL.inputSize == 784u && strategy < 0 ) {
			mode = std::uniform_int_distribution< int >( 2, 3 )( rng );
		}
		if ( oldDim < 2u && mode == 1 ) mode = 0;

		bool xavier    = ( hiddenAct == activationType_e::TANH || hiddenAct == activationType_e::SIGMOID );
		float scaleIn  = std::sqrt( 2.0f / float( std::max( 1u, xavier ? ( inL.inputSize + newDim ) : inL.inputSize ) ) );
		float scaleOut = std::sqrt( 2.0f / float( std::max( 1u, xavier ? ( newDim + outL.outputSize ) : newDim ) ) );
		std::normal_distribution< float > distIn( 0.0f, scaleIn * 0.5f );
		std::normal_distribution< float > distOut( 0.0f, scaleOut * 0.5f );
		std::normal_distribution< float > jitterIn( 0.0f, scaleIn * 0.06f );
		std::normal_distribution< float > jitterOut( 0.0f, scaleOut * 0.06f );

		std::vector< float > newCol( inL.inputSize, 0.0f );
		std::vector< float > newRow( outL.outputSize, 0.0f );
		float newBias = 0.0f;

		if ( mode == 0 ) {
			// Strategy 1: Pure random initialization (weights + bias)
			for ( uint32_t j = 0; j < inL.inputSize; ++j )
				newCol[ j ] = distIn( rng );
			for ( uint32_t k = 0; k < outL.outputSize; ++k )
				newRow[ k ] = distOut( rng );
			newBias = std::normal_distribution< float >( 0.0f, 0.05f )( rng );
			if ( outDesc ) *outDesc = "rand";
		} else if ( mode == 1 ) {
			// Strategy 2: Breeding (blend weights & bias between two existing neurons)
			std::uniform_int_distribution< uint32_t > pickDist( 0u, oldDim - 1u );
			uint32_t pA = pickDist( rng );
			uint32_t pB = pickDist( rng );
			if ( pB == pA ) pB = ( pA + 1u ) % oldDim;
			float alpha = std::uniform_real_distribution< float >( 0.25f, 0.75f )( rng );

			for ( uint32_t j = 0; j < inL.inputSize; ++j ) {
				float wA    = inL.weights[ size_t( j ) * oldDim + pA ];
				float wB    = inL.weights[ size_t( j ) * oldDim + pB ];
				newCol[ j ] = std::lerp( wA, wB, alpha ) + jitterIn( rng );
			}
			for ( uint32_t k = 0; k < outL.outputSize; ++k ) {
				float wA    = outL.weights[ size_t( pA ) * outL.outputSize + k ];
				float wB    = outL.weights[ size_t( pB ) * outL.outputSize + k ];
				newRow[ k ] = ( std::lerp( wA, wB, alpha ) + jitterOut( rng ) ) * 0.75f;
			}
			newBias = std::lerp( inL.biases[ pA ], inL.biases[ pB ], alpha ) + std::normal_distribution< float >( 0.0f, 0.01f )( rng );
			if ( outDesc ) *outDesc = fmt::format( "breed({}+{})", pA, pB );
		} else if ( mode == 3 && inL.inputSize == 784u ) {
			// Strategy 4: 2D Spatial Roll on 28x28 input receptive field (toroidal X/Y shift)
			std::uniform_int_distribution< uint32_t > pickDist( 0u, oldDim - 1u );
			uint32_t srcIdx = pickDist( rng );
			std::uniform_int_distribution< int > shiftDist( -3, 3 );
			int dx = shiftDist( rng );
			int dy = shiftDist( rng );
			if ( dx == 0 && dy == 0 ) dx = 1;

			for ( int y = 0; y < 28; ++y ) {
				int srcY = ( ( y - dy ) % 28 + 28 ) % 28;
				for ( int x = 0; x < 28; ++x ) {
					int srcX       = ( ( x - dx ) % 28 + 28 ) % 28;
					size_t dstJ    = size_t( y * 28 + x );
					size_t srcJ    = size_t( srcY * 28 + srcX );
					newCol[ dstJ ] = inL.weights[ srcJ * oldDim + srcIdx ] + jitterIn( rng );
				}
			}
			for ( uint32_t k = 0; k < outL.outputSize; ++k )
				newRow[ k ] = ( outL.weights[ size_t( srcIdx ) * outL.outputSize + k ] + jitterOut( rng ) ) * 0.70f;
			newBias = inL.biases[ srcIdx ] + std::normal_distribution< float >( 0.0f, 0.01f )( rng );
			if ( outDesc ) *outDesc = fmt::format( "roll2d({}@{:+d},{:+d})", srcIdx, dx, dy );
		} else {
			// Strategy 3: 1D Cyclic rotation (shift incoming weights by N with wrap-around)
			std::uniform_int_distribution< uint32_t > pickDist( 0u, oldDim - 1u );
			uint32_t srcIdx = pickDist( rng );
			for ( uint32_t j = 0; j < inL.inputSize; ++j )
				newCol[ j ] = inL.weights[ size_t( j ) * oldDim + srcIdx ];

			uint32_t shiftN = 1u;
			if ( inL.inputSize > 1u ) {
				shiftN = std::uniform_int_distribution< uint32_t >( 1u, inL.inputSize - 1u )( rng );
				std::rotate( newCol.begin(), newCol.begin() + ptrdiff_t( shiftN ), newCol.end() );
			}
			for ( uint32_t j = 0; j < inL.inputSize; ++j )
				newCol[ j ] += jitterIn( rng );

			for ( uint32_t k = 0; k < outL.outputSize; ++k )
				newRow[ k ] = ( outL.weights[ size_t( srcIdx ) * outL.outputSize + k ] + jitterOut( rng ) ) * 0.70f;
			newBias = inL.biases[ srcIdx ] + std::normal_distribution< float >( 0.0f, 0.01f )( rng );
			if ( outDesc ) *outDesc = fmt::format( "rot({}@{})", srcIdx, shiftN );
		}

		std::vector< float > nextInW( size_t( inL.inputSize ) * newDim );
		for ( uint32_t j = 0; j < inL.inputSize; ++j ) {
			std::copy_n( &inL.weights[ size_t( j ) * oldDim ], oldDim, &nextInW[ size_t( j ) * newDim ] );
			nextInW[ size_t( j ) * newDim + oldDim ] = newCol[ j ];
		}
		inL.weights    = std::move( nextInW );
		inL.outputSize = newDim;
		inL.biases.push_back( newBias );
		inL.weightMomentum.assign( inL.weights.size(), 0.0f );
		inL.weightVel.assign( inL.weights.size(), 0.0f );
		inL.biasMomentum.assign( newDim, 0.0f );
		inL.biasVel.assign( newDim, 0.0f );

		std::vector< float > nextOutW( size_t( newDim ) * outL.outputSize );
		std::copy( outL.weights.begin(), outL.weights.end(), nextOutW.begin() );
		for ( uint32_t k = 0; k < outL.outputSize; ++k ) {
			nextOutW[ size_t( oldDim ) * outL.outputSize + k ] = newRow[ k ];
		}
		outL.weights   = std::move( nextOutW );
		outL.inputSize = newDim;
		outL.weightMomentum.assign( outL.weights.size(), 0.0f );
		outL.weightVel.assign( outL.weights.size(), 0.0f );
		outL.biasMomentum.assign( outL.outputSize, 0.0f );
		outL.biasVel.assign( outL.outputSize, 0.0f );

		topology[ hiddenIdx + 1 ] = newDim;
		preActivations[ hiddenIdx ].assign( newDim, 0.0f );
		activations[ hiddenIdx ].assign( newDim, 0.0f );
		for ( auto& ts : threadScratch )
			ts.configure( topology );
		return ( true );
	}

	bool removeNeuronAtIndex( size_t hiddenIdx, uint32_t drop ) {
		if ( hiddenIdx + 1 >= layers.size() || topology[ hiddenIdx + 1 ] <= 4u ) return false;
		auto& inL	= layers[ hiddenIdx ];
		auto& outL	= layers[ hiddenIdx + 1 ];
		uint32_t oldDim = inL.outputSize;
		if ( drop >= oldDim ) return false;
		uint32_t newDim = oldDim - 1u;

		std::vector< float > nextInW( size_t( inL.inputSize ) * newDim );
		for ( uint32_t j = 0; j < inL.inputSize; ++j ) {
			const float* srcRow = &inL.weights[ size_t( j ) * oldDim ];
			float* dstRow	    = &nextInW[ size_t( j ) * newDim ];
			if ( drop > 0u ) std::copy_n( srcRow, drop, dstRow );
			if ( drop + 1u < oldDim ) std::copy_n( srcRow + drop + 1u, oldDim - drop - 1u, dstRow + drop );
		}
		inL.weights    = std::move( nextInW );
		inL.outputSize = newDim;
		inL.biases.erase( inL.biases.begin() + drop );
		inL.weightMomentum.assign( inL.weights.size(), 0.0f );
		inL.weightVel.assign( inL.weights.size(), 0.0f );
		inL.biasMomentum.assign( newDim, 0.0f );
		inL.biasVel.assign( newDim, 0.0f );

		std::vector< float > nextOutW( size_t( newDim ) * outL.outputSize );
		if ( drop > 0u ) std::copy_n( outL.weights.data(), size_t( drop ) * outL.outputSize, nextOutW.data() );
		if ( drop + 1u < oldDim ) {
			std::copy_n( outL.weights.data() + size_t( drop + 1u ) * outL.outputSize, size_t( oldDim - drop - 1u ) * outL.outputSize,
				     nextOutW.data() + size_t( drop ) * outL.outputSize );
		}
		outL.weights   = std::move( nextOutW );
		outL.inputSize = newDim;
		outL.weightMomentum.assign( outL.weights.size(), 0.0f );
		outL.weightVel.assign( outL.weights.size(), 0.0f );
		outL.biasMomentum.assign( outL.outputSize, 0.0f );
		outL.biasVel.assign( outL.outputSize, 0.0f );

		topology[ hiddenIdx + 1 ] = newDim;
		preActivations[ hiddenIdx ].assign( newDim, 0.0f );
		activations[ hiddenIdx ].assign( newDim, 0.0f );
		for ( auto& ts : threadScratch )
			ts.configure( topology );
		return true;
	}

	bool removeWeakestNeuronFromLayer( size_t hiddenIdx, std::mt19937& rng, float jitterBlend = 0.15f ) {
		if ( hiddenIdx + 1 >= layers.size() || topology[ hiddenIdx + 1 ] <= 4u ) return false;
		const auto& inL	  = layers[ hiddenIdx ];
		const auto& outL  = layers[ hiddenIdx + 1 ];
		uint32_t dim	  = inL.outputSize;
		uint32_t bestDrop = 0u;
		float lowestScore = 1e30f;
		std::uniform_real_distribution< float > noiseDist( 1.0f - jitterBlend, 1.0f + jitterBlend );

		for ( uint32_t i = 0; i < dim; ++i ) {
			float inNormSq = 0.0f;
			for ( uint32_t j = 0; j < inL.inputSize; ++j ) {
				float w = inL.weights[ size_t( j ) * dim + i ];
				inNormSq += w * w;
			}
			float outNormSq	    = 0.0f;
			const float* outRow = &outL.weights[ size_t( i ) * outL.outputSize ];
			for ( uint32_t k = 0; k < outL.outputSize; ++k ) {
				outNormSq += outRow[ k ] * outRow[ k ];
			}
			float impact = std::sqrt( inNormSq * outNormSq ) * noiseDist( rng );
			if ( impact < lowestScore ) {
				lowestScore = impact;
				bestDrop    = i;
			}
		}
		return removeNeuronAtIndex( hiddenIdx, bestDrop );
	}

	bool removeNeuronFromLayer( size_t hiddenIdx, std::mt19937& rng ) {
		if ( hiddenIdx + 1 >= layers.size() || topology[ hiddenIdx + 1 ] <= 4u ) return false;
		auto& inL	= layers[ hiddenIdx ];
		auto& outL	= layers[ hiddenIdx + 1 ];
		uint32_t oldDim = inL.outputSize;
		uint32_t newDim = oldDim - 1u;
		std::uniform_int_distribution< uint32_t > pickDist( 0u, oldDim - 1u );
		uint32_t drop = pickDist( rng );

		std::vector< float > nextInW( size_t( inL.inputSize ) * newDim );
		for ( uint32_t j = 0; j < inL.inputSize; ++j ) {
			const float* srcRow = &inL.weights[ size_t( j ) * oldDim ];
			float* dstRow	    = &nextInW[ size_t( j ) * newDim ];
			if ( drop > 0u ) std::copy_n( srcRow, drop, dstRow );
			if ( drop + 1u < oldDim ) std::copy_n( srcRow + drop + 1u, oldDim - drop - 1u, dstRow + drop );
		}
		inL.weights    = std::move( nextInW );
		inL.outputSize = newDim;
		inL.biases.erase( inL.biases.begin() + drop );
		inL.weightMomentum.assign( inL.weights.size(), 0.0f );
		inL.biasMomentum.assign( newDim, 0.0f );

		std::vector< float > nextOutW( size_t( newDim ) * outL.outputSize );
		if ( drop > 0u ) std::copy_n( outL.weights.data(), size_t( drop ) * outL.outputSize, nextOutW.data() );
		if ( drop + 1u < oldDim ) {
			std::copy_n( outL.weights.data() + size_t( drop + 1u ) * outL.outputSize, size_t( oldDim - drop - 1u ) * outL.outputSize,
				     nextOutW.data() + size_t( drop ) * outL.outputSize );
		}
		outL.weights   = std::move( nextOutW );
		outL.inputSize = newDim;
		outL.weightMomentum.assign( outL.weights.size(), 0.0f );
		outL.biasMomentum.assign( outL.outputSize, 0.0f );

		topology[ hiddenIdx + 1 ] = newDim;
		preActivations[ hiddenIdx ].assign( newDim, 0.0f );
		activations[ hiddenIdx ].assign( newDim, 0.0f );
		for ( auto& ts : threadScratch )
			ts.configure( topology );
		return true;
	}
	bool insertHiddenLayer( size_t layerIdx, uint32_t newWidth, std::mt19937& rng ) {
		// Splits layers[layerIdx] (inDim -> outDim) into (inDim -> newWidth) + (newWidth -> outDim)
		if ( layerIdx >= layers.size() || layers.size() >= 8 ) return false;
		newWidth	= std::clamp( newWidth, 4u, 1024u );
		uint32_t inDim	= layers[ layerIdx ].inputSize;
		uint32_t outDim = layers[ layerIdx ].outputSize;

		nnLayer_t first{};
		nnLayer_t second{};
		bool xavier = ( hiddenAct == activationType_e::TANH || hiddenAct == activationType_e::SIGMOID );
		first.init( inDim, newWidth, rng(), xavier );
		second.init( newWidth, outDim, rng(), xavier );

		// Scale down new weights slightly so inserting a layer doesn't explode initial activations
		for ( float& w : first.weights )
			w *= 0.65f;
		for ( float& w : second.weights )
			w *= 0.65f;

		layers[ layerIdx ] = std::move( first );
		layers.insert( layers.begin() + ptrdiff_t( layerIdx + 1 ), std::move( second ) );
		topology.insert( topology.begin() + ptrdiff_t( layerIdx + 1 ), newWidth );

		preActivations.resize( layers.size() );
		activations.resize( layers.size() );
		for ( size_t l = 0; l < layers.size(); ++l ) {
			preActivations[ l ].assign( layers[ l ].outputSize, 0.0f );
			activations[ l ].assign( layers[ l ].outputSize, 0.0f );
		}
		for ( auto& ts : threadScratch )
			ts.configure( topology );
		return true;
	}

	bool removeHiddenLayer( size_t hiddenIdx, std::mt19937& rng ) {
		// Collapses hidden layer (hiddenIdx + 1) by composing W_merged = W1 * W2
		( void )rng;
		if ( layers.size() <= 1 || hiddenIdx + 1 >= layers.size() ) return false;
		const auto& l1	= layers[ hiddenIdx ];
		const auto& l2	= layers[ hiddenIdx + 1 ];
		uint32_t inDim	= l1.inputSize;
		uint32_t midDim = l1.outputSize;
		uint32_t outDim = l2.outputSize;

		nnLayer_t merged{};
		merged.init( inDim, outDim, 1u, false );
		std::fill( merged.weights.begin(), merged.weights.end(), 0.0f );
		for ( uint32_t j = 0; j < inDim; ++j ) {
			const float* w1Row = &l1.weights[ size_t( j ) * midDim ];
			float* dstRow	   = &merged.weights[ size_t( j ) * outDim ];
			for ( uint32_t m = 0; m < midDim; ++m ) {
				float a		   = w1Row[ m ];
				const float* w2Row = &l2.weights[ size_t( m ) * outDim ];
				for ( uint32_t k = 0; k < outDim; ++k ) {
					dstRow[ k ] += a * w2Row[ k ];
				}
			}
		}
		for ( uint32_t k = 0; k < outDim; ++k ) {
			float b = l2.biases[ k ];
			for ( uint32_t m = 0; m < midDim; ++m ) {
				b += l1.biases[ m ] * l2.weights[ size_t( m ) * outDim + k ];
			}
			merged.biases[ k ] = b;
		}

		layers[ hiddenIdx ] = std::move( merged );
		layers.erase( layers.begin() + ptrdiff_t( hiddenIdx + 1 ) );
		topology.erase( topology.begin() + ptrdiff_t( hiddenIdx + 1 ) );

		preActivations.resize( layers.size() );
		activations.resize( layers.size() );
		for ( size_t l = 0; l < layers.size(); ++l ) {
			preActivations[ l ].assign( layers[ l ].outputSize, 0.0f );
			activations[ l ].assign( layers[ l ].outputSize, 0.0f );
		}
		for ( auto& ts : threadScratch )
			ts.configure( topology );
		return true;
	}
	bool pruneWeakestGlobal( std::span< const mnistSample_t > calibSet, size_t& outLayerIdx, float& outScore ) {
		if ( layers.size() < 2 ) return false;
		size_t numHidden = layers.size() - 1;

		// Estimate mean activation per hidden neuron on a small calibration slice (up to 256 samples)
		std::vector< std::vector< float > > meanAct( numHidden );
		for ( size_t h = 0; h < numHidden; ++h )
			meanAct[ h ].assign( layers[ h ].outputSize, 0.0f );

		size_t calibN = std::min< size_t >( calibSet.size(), 256u );
		if ( calibN > 0 ) {
			for ( size_t s = 0; s < calibN; ++s ) {
				for ( size_t l = 0; l < layers.size(); ++l ) {
					std::span< const float > in = ( l == 0 ) ? std::span< const float >( calibSet[ s ].pixels )
										 : std::span< const float >( activations[ l - 1 ] );
					forwardLinear( layers[ l ], in, preActivations[ l ], activations[ l ], l < numHidden, hiddenAct );
					if ( l < numHidden ) {
						for ( uint32_t i = 0; i < activations[ l ].size(); ++i )
							meanAct[ l ][ i ] += std::abs( activations[ l ][ i ] );
					}
				}
			}
			float invN = 1.0f / float( calibN );
			for ( size_t h = 0; h < numHidden; ++h )
				for ( float& v : meanAct[ h ] )
					v *= invN;
		}

		bool found	  = false;
		size_t bestLayer  = 0;
		uint32_t bestNode = 0;
		float lowestImp	  = 1e30f;

		for ( size_t h = 0; h < numHidden; ++h ) {
			if ( topology[ h + 1 ] <= 4u ) continue;
			const auto& inL	 = layers[ h ];
			const auto& outL = layers[ h + 1 ];
			uint32_t dim	 = inL.outputSize;

			for ( uint32_t i = 0; i < dim; ++i ) {
				float inSq = 0.0f;
				for ( uint32_t j = 0; j < inL.inputSize; ++j ) {
					float w = inL.weights[ size_t( j ) * dim + i ];
					inSq += w * w;
				}
				float outSq	    = 0.0f;
				const float* outRow = &outL.weights[ size_t( i ) * outL.outputSize ];
				for ( uint32_t k = 0; k < outL.outputSize; ++k )
					outSq += outRow[ k ] * outRow[ k ];

				float actScale = ( calibN > 0 ) ? ( 0.15f + meanAct[ h ][ i ] ) : 1.0f;
				float imp      = std::sqrt( inSq * outSq ) * actScale;
				if ( imp < lowestImp ) {
					lowestImp = imp;
					bestLayer = h;
					bestNode  = i;
					found	  = true;
				}
			}
		}
		if ( !found ) return false;

		// Bias compensation: fold pruned neuron's average output into downstream biases
		if ( calibN > 0 ) {
			auto& outL	    = layers[ bestLayer + 1 ];
			const float* outRow = &outL.weights[ size_t( bestNode ) * outL.outputSize ];
			float avgA	    = meanAct[ bestLayer ][ bestNode ];
			for ( uint32_t k = 0; k < outL.outputSize; ++k )
				outL.biases[ k ] += avgA * outRow[ k ];
		}

		outLayerIdx = bestLayer;
		outScore    = lowestImp;
		return removeNeuronAtIndex( bestLayer, bestNode );
	}
	int prunePercentageScattered( std::span< const mnistSample_t > calibSet, float fraction, uint32_t seed = 0u ) {
		if ( layers.size() < 2 || fraction <= 0.0f ) return 0;
		size_t numHidden = layers.size() - 1;
		fraction	 = std::clamp( fraction, 0.005f, 0.50f );

		// 1. Measure mean activation per hidden neuron across up to 256 calibration images
		std::vector< std::vector< float > > meanAct( numHidden );
		size_t totalHiddenNeurons = 0;
		for ( size_t h = 0; h < numHidden; ++h ) {
			meanAct[ h ].assign( layers[ h ].outputSize, 0.0f );
			totalHiddenNeurons += layers[ h ].outputSize;
		}
		if ( totalHiddenNeurons == 0 ) return 0;

		size_t calibN = std::min< size_t >( calibSet.size(), 256u );
		if ( calibN > 0 ) {
			for ( size_t s = 0; s < calibN; ++s ) {
				for ( size_t l = 0; l < layers.size(); ++l ) {
					std::span< const float > in = ( l == 0 ) ? std::span< const float >( calibSet[ s ].pixels )
										 : std::span< const float >( activations[ l - 1 ] );
					forwardLinear( layers[ l ], in, preActivations[ l ], activations[ l ], l < numHidden, hiddenAct );
					if ( l < numHidden ) {
						for ( uint32_t i = 0; i < activations[ l ].size(); ++i )
							meanAct[ l ][ i ] += std::abs( activations[ l ][ i ] );
					}
				}
			}
			float invN = 1.0f / float( calibN );
			for ( size_t h = 0; h < numHidden; ++h )
				for ( float& v : meanAct[ h ] )
					v *= invN;
		}

		// 2. Pool ALL hidden neurons across ALL layers into one global candidate list
		if ( seed == 0u ) seed = std::random_device{}();
		std::mt19937 rng( seed );
		std::uniform_real_distribution< float > scatterDist( 0.80f, 1.25f );

		struct globalCand_t {
			size_t layerIdx;
			uint32_t neuronIdx;
			float score;
		};
		std::vector< globalCand_t > pool;
		pool.reserve( totalHiddenNeurons );

		for ( size_t h = 0; h < numHidden; ++h ) {
			uint32_t curDim	 = topology[ h + 1 ];
			const auto& inL	 = layers[ h ];
			const auto& outL = layers[ h + 1 ];

			for ( uint32_t i = 0; i < curDim; ++i ) {
				float inSq = 0.0f;
				for ( uint32_t j = 0; j < inL.inputSize; ++j ) {
					float w = inL.weights[ size_t( j ) * curDim + i ];
					inSq += w * w;
				}
				float outSq	    = 0.0f;
				const float* outRow = &outL.weights[ size_t( i ) * outL.outputSize ];
				for ( uint32_t k = 0; k < outL.outputSize; ++k )
					outSq += outRow[ k ] * outRow[ k ];

				float actScale = ( calibN > 0 ) ? ( 0.15f + meanAct[ h ][ i ] ) : 1.0f;
				pool.push_back( { h, i, std::sqrt( inSq * outSq ) * actScale * scatterDist( rng ) } );
			}
		}

		// 3. Rank globally across the entire network and select the weakest percentage
		std::sort( pool.begin(), pool.end(), []( const globalCand_t& a, const globalCand_t& b ) { return a.score < b.score; } );
		uint32_t targetDrop = std::max( 1u, uint32_t( std::round( float( totalHiddenNeurons ) * fraction ) ) );

		std::vector< uint32_t > remainingPerLayer( numHidden );
		for ( size_t h = 0; h < numHidden; ++h )
			remainingPerLayer[ h ] = topology[ h + 1 ];

		std::vector< std::vector< uint32_t > > dropByLayer( numHidden );
		uint32_t picked = 0;
		for ( const auto& c : pool ) {
			if ( picked >= targetDrop ) break;
			if ( remainingPerLayer[ c.layerIdx ] <= 4u ) continue;
			remainingPerLayer[ c.layerIdx ]--;
			dropByLayer[ c.layerIdx ].push_back( c.neuronIdx );
			picked++;
		}

		// 4. Apply bias compensation & remove selected indices in descending order per layer
		int totalPruned = 0;
		for ( size_t h = 0; h < numHidden; ++h ) {
			auto& toDrop = dropByLayer[ h ];
			if ( toDrop.empty() ) continue;
			std::sort( toDrop.rbegin(), toDrop.rend() );
			for ( uint32_t dropIdx : toDrop ) {
				if ( calibN > 0 ) {
					auto& nextL	    = layers[ h + 1 ];
					const float* outRow = &nextL.weights[ size_t( dropIdx ) * nextL.outputSize ];
					float avgA	    = meanAct[ h ][ dropIdx ];
					for ( uint32_t k = 0; k < nextL.outputSize; ++k )
						nextL.biases[ k ] += avgA * outRow[ k ];
				}
				if ( removeNeuronAtIndex( h, dropIdx ) ) totalPruned++;
			}
		}
		return totalPruned;
	}
};

#endif
