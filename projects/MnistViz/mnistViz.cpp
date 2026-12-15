// =============================================================================
// mnistViz.cpp - CPU MLP, Dataset Gallery, Loss Graph & 3D Network Viz
// =============================================================================
#include "cpuNeuralNet.h"
#include "engine.h"
#include "gpuNeuralNet.h"
#include "mnistLeaderboard.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fmt/format.h>
#include <functional>
#include <string>
#include <vector>

namespace {

struct lossCandle_t {
	float open  = 0.0f;
	float high  = 0.0f;
	float low   = 0.0f;
	float close = 0.0f;
};

struct esSearchState_t {
	std::vector< cpuNeuralNet_t::netSnapshot_t > structSnaps;
	std::vector< std::string > structSummaries;
	bool active		  = false;
	bool useGpu		  = false;
	int parentIdx		  = 0;
	float parentAcc		  = 0.0f;
	float parentLr		  = 0.015f;
	float parentMom		  = 0.90f;
	float parentDecay	  = 0.0001f;
	float parentDrop	  = 0.0f;
	optimizerType_e parentOpt = optimizerType_e::SGD_MOMENTUM;

	cpuNeuralNet_t::netSnapshot_t parentSnap{};
	cpuNeuralNet_t::netSnapshot_t bestSnap{};
	std::string bestSummary;
	uint32_t baseHits = 0u;
	float baseLoss	  = 1e9f;
	uint32_t bestHits = 0u;
	float bestLoss	  = 1e9f;

	int structTrials	= 0;
	int structDone		= 0;
	int totalJitters	= 0;
	int jittersDone		= 0;
	uint32_t esSeed		= 0u;
	float jitterStd		= 0.0022f;
	uint32_t bestJitterSeed = 0u;
	bool jitterRanOnGpu	= false;
	std::chrono::high_resolution_clock::time_point tStart{};
};

struct logLine_t {
	std::string text;
	glm::ivec3 color{ 225, 225, 235 };
};

struct mnistVizApp_t : public engineBase_t {
	float parentBaselineAcc = 0.0f;
	float plateauRefAcc     = 0.0f;
	uint32_t stallEpochs	= 0;
	uint32_t rescueStage	= 0;
	mnistDataset_t dataset;
	cpuNeuralNet_t net;
	gpuNeuralNet_t gpuNet;
	mnistLeaderboard_t leaderboard;
	esSearchState_t esSearch;
	std::string currentRunTimestamp;

	static std::string makeNowTimestamp() {
		std::time_t now = std::time( nullptr );
		std::tm tm{};
#if defined( _WIN32 )
		localtime_s( &tm, &now );
#else
		localtime_r( &now, &tm );
#endif
		char buf[ 32 ]{};
		std::strftime( buf, sizeof( buf ), "%m/%d %H:%M:%S", &tm );
		return std::string( buf );
	}

	std::vector< uint32_t > activeTopology = { 784u, 256u, 10u };
	std::vector< uint32_t > trainIndices;

	size_t trainCursor	 = 0;
	size_t samplesSinceGraph = 0;
	int testCursor		 = 0;
	int galleryScrollRow	 = 0;
	int logScrollOffset	 = 0;
	int leaderboardScrollRow = 0;
	bool galleryUseTrain	 = false;
	uint32_t epoch		 = 0;
	uint64_t totalSeen	 = 0;
	uint32_t lastCorrect	 = 0;
	float avgLoss		 = 0.0f;
	float testAccuracy	 = 0.0f;
	float bestRunAccuracy	 = 0.0f;
	float samplesPerSec	 = 0.0f;
	float wheelAccum	 = 0.0f;
	float cycleTimer	 = 0.0f;
	float fadeBlend		 = 1.0f;
	int prevSampleIdx	 = -1;
	std::array< float, 28 * 28 > blendedPixels{};

	std::vector< float > lossHistory;
	std::vector< lossCandle_t > lossCandles;
	float candleOpen = -1.0f;
	float candleHigh = 0.0f;
	float candleLow	 = 1e9f;
	std::vector< float > accHistory;
	static constexpr size_t MAX_HISTORY = 240;

	// Nearest-sampled 28x28 GPU texture & target rect inside Inspector
	uint32_t digitTexId    = bindless::INVALID_HANDLE;
	int uploadedSampleIdx  = -1;
	bool uploadedFromTrain = false;
	glm::ivec4 inspTexRect{ 0 };

	// 3D sphere & additive line buffers
	allocatedBuffer_t addLineBuffers[ FRAME_OVERLAP ]{};
	uint32_t addLineCapacities[ FRAME_OVERLAP ]{};
	uint32_t addLineSlot  = 0;
	uint32_t addLineCount = 0;

	std::vector< glm::vec3 > outputWorldPos;
	std::vector< uint32_t > cachedLayoutTopology;
	std::vector< std::vector< glm::vec4 > > layerNodeState;
	std::vector< allocatedBuffer_t > layerNodeBufs;
	std::vector< size_t > layerNodeCaps;
	std::vector< float > layerDiscRadii;
	float nodeYaw	= 0.42f;
	float nodePitch = 0.16f;
	float nodeScale = 1.0f;
	glm::vec2 nodePan{ 0.24f, 0.05f };

	std::chrono::high_resolution_clock::time_point epochStartTime;
	std::deque< logLine_t > terminalLog;
	static constexpr size_t MAX_LOG_LINES = 256;

	void pushLog( std::string msg, glm::ivec3 col = { 225, 225, 235 } ) {
		terminalLog.push_back( { std::move( msg ), col } );
		while ( terminalLog.size() > MAX_LOG_LINES ) {
			terminalLog.pop_front();
		}
		if ( logScrollOffset > 0 ) logScrollOffset++;
	}

	void updateLastLog( std::string msg, glm::ivec3 col = { 130, 235, 195 } ) {
		if ( terminalLog.empty() ) {
			pushLog( std::move( msg ), col );
		} else {
			terminalLog.back() = { std::move( msg ), col };
		}
	}

	const std::vector< mnistSample_t >& activeGallerySplit() const { return ( galleryUseTrain ? dataset.train : dataset.test ); }

	void stepTestCursor( int delta ) {
		prevSampleIdx	  = testCursor;
		fadeBlend	  = 0.0f;
		const auto& split = activeGallerySplit();
		if ( split.empty() ) return;
		int count  = int( split.size() );
		testCursor = ( ( testCursor + delta ) % count + count ) % count;
	}

	void toggleGallerySplit() {
		galleryUseTrain	 = !galleryUseTrain;
		galleryScrollRow = 0;
		testCursor	 = 0;
	}

	void shuffleTrainingData() {
		if ( !dataset.loaded || dataset.train.size() < 2 ) return;
		std::mt19937 rng( genSeed() );
		std::shuffle( dataset.train.begin(), dataset.train.end(), rng );
	}
	void resetNetwork() {
		shuffleTrainingData();
		net.init( activeTopology );
		gpuNet.weightsDirty = true;
		trainCursor	    = 0;
		samplesSinceGraph   = 0;
		epoch		    = 0;
		totalSeen	    = 0;
		lastCorrect	    = 0;
		avgLoss		    = 0.0f;
		testAccuracy	    = 0.0f;
		bestRunAccuracy	    = 0.0f;
		parentBaselineAcc   = 0.0f;
		logScrollOffset	    = 0;
		lossHistory.clear();
		lossCandles.clear();
		candleOpen = -1.0f;
		candleHigh = 0.0f;
		candleLow  = 1e9f;
		accHistory.clear();
		epochStartTime	    = std::chrono::high_resolution_clock::now();
		currentRunTimestamp = makeNowTimestamp();
		pushLog( fmt::format( "[INIT] Topology: [{}] | Act: {} ({} FC layer{})", net.topologyString(), activationName( net.hiddenAct ),
				      net.layers.size(), net.layers.size() == 1 ? "" : "s" ),
			 { 195, 165, 255 } );
		pushLog( "[PAUS] Training paused - check 'Run CPU Training' to start", { 245, 200, 110 } );
		if ( dataset.loaded ) evaluateTestSet( "Initial" );
	}

	void randomizeTopology() {
		std::mt19937 rng( genSeed() );
		std::uniform_real_distribution< float > unitDist( 0.0f, 1.0f );
		std::discrete_distribution< int > numHiddenDist( { 1, 5, 5, 3, 2, 1 } ); // 0..5 hidden layers, biased to 1..3
		int hiddenCount = numHiddenDist( rng );
		std::vector< uint32_t > dims;
		dims.reserve( size_t( hiddenCount ) + 2 );
		dims.push_back( 784u );
		for ( int i = 0; i < hiddenCount; ++i ) {
			float skewed = std::pow( unitDist( rng ), 2.6f );
			uint32_t w   = 4u + uint32_t( std::round( skewed * 252.0f ) );
			dims.push_back( std::clamp( w, 4u, 256u ) );
		}
		dims.push_back( 10u );
		activeTopology = std::move( dims );
		gpuNet.init( &vkCtx, &pipelines, dataset );
		resetNetwork();
		gui.setString( "mnistControls", "txtTopo", net.topologyString() );
	}

	void pruneWeakestNeuronsNow() {
		if ( net.layers.size() < 2 ) return;
		gpuNet.syncBackToCpu( net );
		int pct	   = std::clamp( gui.getInt( "mnistControls", "sldPrunePct" ), 1, 50 );
		int pruned = net.prunePercentageScattered( dataset.test, float( pct ) / 100.0f, genSeed() );
		if ( pruned > 0 ) {
			activeTopology	    = net.topology;
			gpuNet.weightsDirty = true;
			gui.setString( "mnistControls", "txtTopo", net.topologyString() );
			size_t pCount = 0;
			for ( const auto& l : net.layers )
				pCount += l.weights.size() + l.biases.size();
			pushLog( fmt::format( "[PRUN] Pruned {}% ({} neurons scattered across layers) -> [{}] ({} params)", pct, pruned,
					      net.topologyString(), pCount ),
				 { 245, 200, 110 } );
			if ( dataset.loaded ) evaluateTestSet( "Pruned" );
		} else {
			pushLog( "[PRUN] All hidden layers already at minimum width (4 neurons)", { 180, 180, 200 } );
		}
	}

	void applyTopologyFromUi() {
		std::string raw = gui.getString( "mnistControls", "txtTopo" );
		auto parsed	= cpuNeuralNet_t::parseTopology( raw );
		if ( parsed.empty() ) {
			pushLog( fmt::format( "[ERR ] Invalid topology '{}' (must start with 784 and end with 10)", raw ), { 255, 110, 145 } );
			return;
		}
		activeTopology = std::move( parsed );
		gpuNet.init( &vkCtx, &pipelines, dataset );
		resetNetwork();
		gui.setString( "mnistControls", "txtTopo", net.topologyString() );
	}

	void randomizeRunAndHyperparams() {
		std::mt19937 rng( genSeed() );
		std::uniform_real_distribution< float > unitDist( 0.0f, 1.0f );

		int totalSaved = int( leaderboard.entries.size() );
		if ( totalSaved > 0 ) {
			float skewedRank = std::pow( unitDist( rng ), 3.2f );
			int parentIdx	 = std::clamp( int( std::floor( skewedRank * float( totalSaved ) ) ), 0, totalSaved - 1 );
			spawnMutantFromLeaderboardEntry( parentIdx );
			return;
		}

		std::uniform_int_distribution< int > actDist( 0, 4 );
		std::uniform_real_distribution< float > momDist( 0.65f, 0.96f );
		auto newOpt    = optimizerType_e( std::uniform_int_distribution< int >( 0, 4 )( rng ) );
		float newLr    = defaultLrForOptimizer( newOpt ) * std::pow( 1.6f, unitDist( rng ) * 2.0f - 0.8f ); //
								      
		float newMom   = momDist( rng );
		float newDecay = ( unitDist( rng ) < 0.20f ) ? 0.0f : ( 0.00001f * std::pow( 200.0f, unitDist( rng ) ) );
		float newDrop  = ( unitDist( rng ) < 0.25f ) ? 0.0f : ( unitDist( rng ) * 0.35f );
		auto newAct    = activationType_e( actDist( rng ) );

		net.hiddenAct	 = newAct;
		net.learningRate = newLr;
		net.momentum	 = newMom;
		net.weightDecay	 = newDecay;
		net.dropoutRate	 = newDrop;

		gui.setInt( "mnistControls", "drpOptimizer", int( newOpt ) );
		gui.setInt( "mnistControls", "drpActivation", int( newAct ) );
		gui.setFloat( "mnistControls", "sldLr", newLr );
		gui.setFloat( "mnistControls", "sldMomentum", newMom );
		gui.setFloat( "mnistControls", "sldDecay", newDecay );
		gui.setFloat( "mnistControls", "sldDropout", newDrop );

		randomizeTopology();
		pushLog( fmt::format( "[AUTO] New Run -> Act: {} | LR: {:.5f} | Mom: {:.4f} | L2: {:.5f}", activationName( newAct ), newLr, newMom,
				      newDecay ),
			 { 195, 165, 255 } );
	}

	static float defaultLrForOptimizer( optimizerType_e opt ) {
		switch ( opt ) {
			case optimizerType_e::LION:
				return 0.00025f;
			case optimizerType_e::ADAMW:
			case optimizerType_e::RMSPROP:
				return 0.0012f;
			case optimizerType_e::NESTEROV:
			case optimizerType_e::SGD_MOMENTUM:
			default:
				return 0.012f;
		}
	}

	static std::pair< float, float > lrBoundsForOptimizer( optimizerType_e opt ) {
		switch ( opt ) {
			case optimizerType_e::LION:
				return { 0.00003f, 0.0012f };
			case optimizerType_e::ADAMW:
			case optimizerType_e::RMSPROP:
				return { 0.0001f, 0.005f };
			case optimizerType_e::NESTEROV:
			case optimizerType_e::SGD_MOMENTUM:
			default:
				return { 0.0002f, 0.045f };
		}
	}

	void applyConvergenceAssist() {
		if ( gui.getInt( "mnistControls", "chkAutoAssist" ) == 0 ) return;

		if ( testAccuracy > plateauRefAcc + 0.04f ) {
			plateauRefAcc = testAccuracy;
			stallEpochs   = 0;
			rescueStage   = 0;
			return;
		}

		stallEpochs++;
		if ( stallEpochs < 3 ) return;

		stallEpochs = 0;
		rescueStage++;
		float lr	      = gui.getFloat( "mnistControls", "sldLr" );
		float mom	      = gui.getFloat( "mnistControls", "sldMomentum" );
		float decay	      = gui.getFloat( "mnistControls", "sldDecay" );
		float drop	      = gui.getFloat( "mnistControls", "sldDropout" );
		auto [ minLr, maxLr ] = lrBoundsForOptimizer( net.optimizer );
		bool highAccBasin     = ( testAccuracy >= 98.5f );

		if ( rescueStage % 3 == 1 ) {
			// Stage 1: Smooth LR reduction so weights settle into the narrow minimum
			lr  = std::max( minLr, lr * 0.62f );
			mom = std::min( 0.96f, mom + 0.01f );
			gui.setFloat( "mnistControls", "sldLr", lr );
			gui.setFloat( "mnistControls", "sldMomentum", mom );
			pushLog( fmt::format( "[CONV] {} plateau -> LR {:.5f}, Mom {:.4f}", optimizerName( net.optimizer ), lr, mom ),
				 { 130, 225, 245 } );
		} else if ( rescueStage % 3 == 2 ) {
			// Stage 2: Gentle regularization (skip destructive weight jitter once above 98.5%)
			if ( highAccBasin ) {
				decay = std::clamp( decay * 0.85f + 0.00003f, 0.0f, 0.003f );
				gui.setFloat( "mnistControls", "sldDecay", decay );
				pushLog( fmt::format( "[CONV] {} basin polish -> L2 {:.5f}", optimizerName( net.optimizer ), decay ),
					 { 195, 165, 255 } );
			} else {
				drop	     = std::min( 0.35f, drop + 0.03f );
				float jitter = 0.008f;
				gpuNet.syncBackToCpu( net );
				net.perturbWeights( jitter );
				gpuNet.weightsDirty = true;
				gui.setFloat( "mnistControls", "sldDropout", drop );
				pushLog( fmt::format( "[CONV] {} saddle escape -> jiggle {:.4f}, Drop {:.3f}", optimizerName( net.optimizer ), jitter,
						      drop ),
					 { 195, 165, 255 } );
			}
		} else {
			// Stage 3: One-way polish switch from Adaptive (AdamW/Lion/RMSprop) -> SGD+Momentum, or gentle LR pulse
			bool isAdaptive = ( net.optimizer == optimizerType_e::ADAMW || net.optimizer == optimizerType_e::RMSPROP ||
					    net.optimizer == optimizerType_e::LION );
			if ( highAccBasin && isAdaptive ) {
				net.optimizer = optimizerType_e::SGD_MOMENTUM;
				lr	      = 0.0045f;
				gui.setInt( "mnistControls", "drpOptimizer", int( net.optimizer ) );
				gui.setFloat( "mnistControls", "sldLr", lr );
				gpuNet.weightsDirty = true;
				pushLog( fmt::format( "[CONV] Late polish -> SGD+Mom (LR {:.5f})", lr ), { 245, 200, 110 } );
			} else {
				lr = std::clamp( lr * 1.85f, minLr * 2.5f, maxLr * 0.65f );
				gui.setFloat( "mnistControls", "sldLr", lr );
				pushLog( fmt::format( "[CONV] {} warm restart -> LR {:.5f}", optimizerName( net.optimizer ), lr ),
					 { 245, 200, 110 } );
			}
		}
	}

	void evaluateTestSet( const std::string& tag ) {
		gpuNet.syncBackToCpu( net );
		if ( !dataset.loaded || dataset.test.empty() ) return;
		auto [ correct, fullTestLoss ] = net.evaluateParallel( dataset.test );
		lastCorrect		       = correct;
		testAccuracy		       = 100.0f * float( correct ) / float( dataset.test.size() );
		accHistory.push_back( testAccuracy );
		if ( accHistory.size() > MAX_HISTORY ) accHistory.erase( accHistory.begin() );
		pushLog( fmt::format( "[EVAL] {:<8} | Correct: {}/{} ({:.2f}%) | Test Loss: {:.5f}", tag, correct, dataset.test.size(), testAccuracy,
				      fullTestLoss ),
			 { 115, 235, 165 } );

		if ( tag == "SaveRank" ) {
			leaderboard.recordModel( net, currentRunTimestamp, testAccuracy, fullTestLoss, lastCorrect, uint32_t( dataset.test.size() ),
						 epoch, leaderboardPath(), true );
		} else if ( tag != "Loaded" && tag != "Perturb" ) {
			if ( testAccuracy >= 98.0f && testAccuracy > bestRunAccuracy && testAccuracy > parentBaselineAcc + 1e-4f ) {
				bestRunAccuracy = testAccuracy;
				if ( leaderboard.recordModel( net, currentRunTimestamp, testAccuracy, fullTestLoss, lastCorrect,
							      uint32_t( dataset.test.size() ), epoch, leaderboardPath(), false ) ) {
					pushLog( fmt::format( "[BEST] Added {:.2f}% (Loss {:.5f}) to Top 50 (Cutoff: {:.2f}%)", testAccuracy,
							      fullTestLoss, leaderboard.cachedMinAcc ),
						 { 245, 215, 110 } );
				}

			} else if ( testAccuracy > bestRunAccuracy ) {
				bestRunAccuracy = testAccuracy;
			}
		}
	}

	void updateBlendedPixels( float dt ) {
		const auto& split = activeGallerySplit();
		if ( !dataset.loaded || split.empty() ) return;
		testCursor = std::clamp( testCursor, 0, int( split.size() ) - 1 );
		if ( prevSampleIdx < 0 || prevSampleIdx >= int( split.size() ) || uploadedFromTrain != galleryUseTrain ) {
			prevSampleIdx = testCursor;
			fadeBlend     = 1.0f;
		}
		if ( prevSampleIdx != testCursor ) {
			fadeBlend = std::min( 1.0f, fadeBlend + std::max( 0.001f, dt ) / 0.45f );
			if ( fadeBlend >= 1.0f ) prevSampleIdx = testCursor;
		}
		float smoothT  = fadeBlend * fadeBlend * ( 3.0f - 2.0f * fadeBlend );
		const auto& pA = split[ size_t( prevSampleIdx ) ].pixels;
		const auto& pB = split[ size_t( testCursor ) ].pixels;
		for ( size_t i = 0; i < blendedPixels.size(); ++i ) {
			blendedPixels[ i ] = glm::mix( pA[ i ], pB[ i ], smoothT );
		}
	}

	void syncDigitTexture() {
		const auto& split = activeGallerySplit();
		if ( !dataset.loaded || split.empty() ) return;
		if ( uploadedSampleIdx == testCursor && fadeBlend >= 1.0f && uploadedFromTrain == galleryUseTrain &&
		     digitTexId != bindless::INVALID_HANDLE ) {
			return;
		}
		image4u_t img{ 28, 28 };
		for ( uint32_t y = 0; y < 28; ++y ) {
			for ( uint32_t x = 0; x < 28; ++x ) {
				float v	  = blendedPixels[ size_t( y * 28 + x ) ];
				uint8_t r = uint8_t( std::clamp( ( 0.06f + 0.94f * v ) * 255.0f, 0.0f, 255.0f ) );
				uint8_t g = uint8_t( std::clamp( ( 0.05f + 0.92f * v ) * 255.0f, 0.0f, 255.0f ) );
				uint8_t b = uint8_t( std::clamp( ( 0.10f + 0.90f * v ) * 255.0f, 0.0f, 255.0f ) );
				img.setAt( x, y, color4u_t{ { r, g, b, 255 } } );
			}
		}
		digitTexId	  = textures.uploadRGBA8( "mnistNearestDigit", img );
		uploadedSampleIdx = testCursor;
		uploadedFromTrain = galleryUseTrain;
	}

	void ensureAddLineCapacity( uint32_t slot, uint32_t n ) {
		if ( n <= addLineCapacities[ slot ] && addLineBuffers[ slot ].buffer != VK_NULL_HANDLE ) return;
		uint32_t nc = std::max( 4096u, addLineCapacities[ slot ] );
		while ( nc < n )
			nc *= 2u;
		if ( addLineBuffers[ slot ].buffer != VK_NULL_HANDLE ) vkCtx.deferDestroyBuffer( addLineBuffers[ slot ] );
		addLineBuffers[ slot ]	  = vkCtx.createBuffer( size_t( nc ) * sizeof( lineVert_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
								VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_AddLines" );
		addLineCapacities[ slot ] = nc;
	}

	void buildNetworkGeometry() {
		gpuNet.syncBackToCpu( net );
		const auto& split = activeGallerySplit();
		if ( !dataset.loaded || split.empty() ) return;

		testCursor	   = std::clamp( testCursor, 0, int( split.size() ) - 1 );
		const auto& sample = split[ size_t( testCursor ) ];
		uint8_t pred	   = net.predict( blendedPixels );
		auto probs	   = net.outputProbs();

		size_t numLayers = net.topology.size();
		std::vector< std::vector< glm::vec3 > > layerPos( numLayers );
		std::vector< spherePoint_t > pts;

		size_t totalNodes = 0;
		for ( uint32_t dim : net.topology )
			totalNodes += dim;
		pts.reserve( totalNodes );

		float cosY = std::cos( nodeYaw ), sinY = std::sin( nodeYaw );
		float cosP = std::cos( nodePitch ), sinP = std::sin( nodePitch );
		float spanX = 1.15f;

		const glm::vec3 idleGrey{ 0.14f, 0.15f, 0.17f };
		const glm::vec3 activeRed{ 1.00f, 0.16f, 0.22f };

		outputWorldPos.clear();

		if ( cachedLayoutTopology != net.topology ) {
			cachedLayoutTopology = net.topology;
			layerNodeState.resize( numLayers );
			layerDiscRadii.resize( numLayers, 0.15f );
			constexpr float GOLDEN_ANGLE = 2.39996323f;

			for ( size_t l = 0; l < numLayers; ++l ) {
				uint32_t count = net.topology[ l ];
				bool isOutput  = ( l + 1 == numLayers );
				auto& st       = layerNodeState[ l ];
				st.resize( count );

				if ( l == 0 && count == 784u ) {
					for ( uint32_t i = 0; i < 784u; ++i ) {
						float gx = float( i % 28u ) - 13.5f;
						float gy = float( i / 28u ) - 13.5f;
						st[ i ]	 = { gy * 0.020f, gx * 0.020f, 0.5f, 0.0065f };
					}
					continue;
				}
				if ( isOutput ) {
					// Straight horizontal line along Z (ly = 0.0f) for digits 0..9
					for ( uint32_t i = 0; i < count; ++i ) {
						float u = ( count > 1 ) ? ( float( i ) / float( count - 1 ) - 0.5f ) : 0.0f;
						st[ i ] = { 0.0f, u * 0.58f, 1.0f, 0.015f };
					}
					continue;
				}

				// Larger disc radius so hidden layers expand proportionally outward relative to individual spheres
				float discR	    = std::clamp( 0.085f + 0.021f * std::sqrt( float( count ) ), 0.12f, 0.58f );
				layerDiscRadii[ l ] = discR;
				float minDist	    = ( 1.65f * discR ) / std::sqrt( float( std::max( 1u, count ) ) );
				std::mt19937 rng( uint32_t( 1337u + l * 7919u + count * 31u ) );
				std::uniform_real_distribution< float > jit( -0.30f * minDist, 0.30f * minDist );

				for ( uint32_t i = 0; i < count; ++i ) {
					float r	 = discR * std::sqrt( ( float( i ) + 0.5f ) / float( count ) );
					float th = float( i ) * GOLDEN_ANGLE;
					st[ i ]	 = { r * std::cos( th ) + jit( rng ), r * std::sin( th ) + jit( rng ), 0.5f, 0.008f };
				}
			}
		}

		if ( layerNodeBufs.size() < numLayers ) {
			layerNodeBufs.resize( numLayers );
			layerNodeCaps.resize( numLayers, 0 );
		}

		for ( size_t l = 0; l < numLayers; ++l ) {
			uint32_t count = net.topology[ l ];
			bool isHidden  = ( l > 0 && l + 1 < numLayers );
			bool isOutput  = ( l + 1 == numLayers );
			layerPos[ l ].resize( count );
			float lx = 0.0f;
			if ( l == 0 ) {
				lx = -0.82f;
			} else if ( numLayers > 2 ) {
				float uNet = float( l - 1 ) / float( numLayers - 2 );
				lx	   = glm::mix( -0.26f, 0.68f, uNet );
			} else {
				lx = 0.45f;
			}
			float baseRadius =
			    isOutput ? 0.015f
				     : ( ( l == 0 ) ? 0.0062f : std::clamp( 0.0095f - 0.00020f * std::sqrt( float( count ) ), 0.0052f, 0.0092f ) );

			auto& st = layerNodeState[ l ];
			if ( isHidden && l < net.layers.size() ) {
				// Read back GPU-relaxed 2D coordinates from previous frame
				if ( layerNodeBufs[ l ].buffer != VK_NULL_HANDLE && layerNodeCaps[ l ] >= count ) {
					const auto* gpuPtr = reinterpret_cast< const glm::vec4* >( layerNodeBufs[ l ].info.pMappedData );
					for ( uint32_t i = 0; i < count; ++i ) {
						st[ i ].x = gpuPtr[ i ].x;
						st[ i ].y = gpuPtr[ i ].y;
					}
				}

				// Compute live per-neuron saliency (||W_in|| * ||W_out||) during training
				const auto& inL	 = net.layers[ l - 1 ];
				const auto& outL = net.layers[ l ];
				float maxImp	 = 1e-6f;
				for ( uint32_t i = 0; i < count; ++i ) {
					float inSq = 0.0f;
					for ( uint32_t j = 0; j < inL.inputSize; ++j ) {
						float w = inL.weights[ size_t( j ) * count + i ];
						inSq += w * w;
					}
					float outSq	    = 0.0f;
					const float* outRow = &outL.weights[ size_t( i ) * outL.outputSize ];
					for ( uint32_t k = 0; k < outL.outputSize; ++k )
						outSq += outRow[ k ] * outRow[ k ];
					float imp = std::sqrt( inSq * outSq );
					st[ i ].z = imp;
					maxImp	  = std::max( maxImp, imp );
				}
				for ( uint32_t i = 0; i < count; ++i ) {
					float sal = std::clamp( st[ i ].z / maxImp, 0.0f, 1.0f );
					st[ i ].z = sal;
					st[ i ].w = baseRadius * glm::mix( 0.45f, 1.65f, sal );
				}

				// Upload updated saliency & radii to GPU SSBO for main-cmd relaxation
				if ( layerNodeBufs[ l ].buffer == VK_NULL_HANDLE || layerNodeCaps[ l ] < count ) {
					if ( layerNodeBufs[ l ].buffer != VK_NULL_HANDLE ) vkCtx.deferDestroyBuffer( layerNodeBufs[ l ] );
					size_t cap	   = std::max< size_t >( 64u, count );
					layerNodeBufs[ l ] = vkCtx.createBuffer( cap * sizeof( glm::vec4 ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
										 VMA_MEMORY_USAGE_CPU_TO_GPU, "Mnist_LayerNodes" );
					layerNodeCaps[ l ] = cap;
				}
				std::memcpy( layerNodeBufs[ l ].info.pMappedData, st.data(), size_t( count ) * sizeof( glm::vec4 ) );
			}

			for ( uint32_t i = 0; i < count; ++i ) {
				float ly	 = st[ i ].x;
				float lz	 = st[ i ].y;
				float sal	 = st[ i ].z;
				float nodeRadius = st[ i ].w;

				float act  = ( l == 0 ) ? blendedPixels[ i ] : net.activations[ l - 1 ][ i ];
				float glow = isOutput ? std::clamp( probs[ i ], 0.0f, 1.0f )
						      : ( ( l == 0 ) ? std::clamp( act, 0.0f, 1.0f ) : std::clamp( act * 0.55f, 0.0f, 1.0f ) );

				glm::vec3 baseCol =
				    isHidden ? glm::mix( glm::vec3( 0.09f, 0.10f, 0.14f ), glm::vec3( 0.24f, 0.26f, 0.38f ), sal ) : idleGrey;
				glm::vec3 col = ( !isOutput && l > 0 && act < -0.02f )
						    ? glm::mix( baseCol, glm::vec3( 0.45f, 0.22f, 0.78f ), std::clamp( -act * 0.65f, 0.0f, 1.0f ) )
						    : glm::mix( baseCol, activeRed, glow );
				if ( isHidden && sal > 0.72f ) {
					col = glm::mix( col, glm::vec3( 1.00f, 0.78f, 0.26f ), ( sal - 0.72f ) * 1.4f );
				}
				if ( isOutput && i == pred && glow > 0.25f ) {
					col = glm::mix( col, glm::vec3( 1.00f, 0.34f, 0.38f ), 0.35f );
				}

				glm::vec3 q = glm::vec3( lx, ly, lz ) * nodeScale;
				glm::vec3 yRot( q.x * cosY - q.z * sinY, q.y, q.x * sinY + q.z * cosY );
				glm::vec3 p( yRot.x + nodePan.x, yRot.y * cosP - yRot.z * sinP + nodePan.y, yRot.y * sinP + yRot.z * cosP - 1.25f );

				layerPos[ l ][ i ] = p;
				if ( isOutput ) outputWorldPos.push_back( p );
				pts.push_back( { glm::vec4( p, nodeRadius * nodeScale ), glm::vec4( col, 1.0f ) } );
			}
		}

		spheres.upload( pts );

		// Teal (+) and Violet-Purple (-) additive connection lines scaled by Connection Brightness
		float bright	 = std::clamp( gui.getFloat( "mnistControls", "sldLineBright" ), 0.0f, 1.0f );
		float minContrib = glm::mix( 0.45f, 0.015f, bright );
		float lineGain	 = ( bright * bright ) * 0.14f;
		std::vector< lineVert_t > verts;
		verts.reserve( 32768 );
		float zeroPick = lineVert_t::encodePick( 0u );

		if ( bright > 0.005f ) {
			for ( size_t l = 0; l < net.layers.size(); ++l ) {
				const auto& layer = net.layers[ l ];
				for ( uint32_t j = 0; j < layer.inputSize; ++j ) {
					float inAct = ( l == 0 ) ? blendedPixels[ j ] : net.activations[ l - 1 ][ j ];
					if ( inAct <= 0.02f ) continue;

					const float* wRow   = &layer.weights[ size_t( j ) * layer.outputSize ];
					const glm::vec3& pA = layerPos[ l ][ j ];
					for ( uint32_t i = 0; i < layer.outputSize; ++i ) {
						float signal = inAct * wRow[ i ];
						float mag    = std::abs( signal );
						if ( mag < minContrib ) continue;

						float alpha = std::clamp( mag * lineGain, 0.003f, 0.085f * bright );
						glm::vec3 rgb =
						    ( signal >= 0.0f ) ? glm::vec3( 0.14f, 0.88f, 0.84f ) : glm::vec3( 0.68f, 0.28f, 0.96f );
						const glm::vec3& pB = layerPos[ l + 1 ][ i ];
						verts.push_back( { glm::vec4( pA, zeroPick ), glm::vec4( rgb, alpha ) } );
						verts.push_back( { glm::vec4( pB, zeroPick ), glm::vec4( rgb, alpha ) } );
					}
				}
			}
		}

		addLineSlot  = uint32_t( vkCtx.frameNumber % FRAME_OVERLAP );
		addLineCount = uint32_t( verts.size() );
		if ( addLineCount >= 2 ) {
			ensureAddLineCapacity( addLineSlot, addLineCount );
			std::memcpy( addLineBuffers[ addLineSlot ].info.pMappedData, verts.data(), size_t( addLineCount ) * sizeof( lineVert_t ) );
			if ( auto* lp = pipelines.get( "Mnist_AdditiveLines" ); lp && !lp->descriptors.empty() ) {
				lp->descriptors.front().size = size_t( addLineCount ) * sizeof( lineVert_t );
			}
		}
	}

	void updateOutputLabels() {
		auto* lblLyr = text.getLayer( "mnistNodeLabels" );
		if ( !lblLyr && text.fonts.count( "term" ) ) {
			lblLyr = &text.addLayer( "mnistNodeLabels", "term", { 0, 0 }, 45 );
		}
		if ( !lblLyr ) return;
		lblLyr->clear();
		lblLyr->visible = !terminal.active && !outputWorldPos.empty();
		if ( !lblLyr->visible || text.screenSize.width == 0 || text.screenSize.height == 0 ) return;

		float ar   = float( text.screenSize.width ) / float( std::max( 1u, text.screenSize.height ) );
		auto probs = net.outputProbs();

		for ( size_t i = 0; i < outputWorldPos.size() && i < 10; ++i ) {
			const glm::vec3& p = outputWorldPos[ i ];
			float s		   = 1.0f / std::max( 0.45f, 1.35f + p.z * 0.55f );
			float ndcX	   = p.x * s / ar;
			float ndcY	   = p.y * s;
			if ( ndcX < -0.98f || ndcX > 0.98f || ndcY < -0.98f || ndcY > 0.98f ) continue;

			int px	= int( std::round( ( ndcX * 0.5f + 0.5f ) * float( text.screenSize.width ) ) );
			int py	= int( std::round( ( ndcY * 0.5f + 0.5f ) * float( text.screenSize.height ) ) );
			int col = int( std::round( float( px - 4 ) / 8.0f ) );
			int row = int( std::round( float( py - 8 ) / 16.0f ) );
			if ( col < 0 || row < 0 || uint32_t( col ) >= lblLyr->cols || uint32_t( row ) >= lblLyr->rows ) continue;

			float prob	  = ( i < probs.size() ) ? probs[ i ] : 0.0f;
			glm::ivec3 colRgb = ( prob > 0.35f ) ? glm::ivec3{ 255, 250, 250 } : glm::ivec3{ 165, 240, 235 };
			lblLyr->writeChar( { uint32_t( col ), uint32_t( row ) }, uint8_t( '0' + i ), colRgb );
		}
	}

	std::filesystem::path leaderboardPath() const {
		return std::filesystem::path( PROJECT_ROOT_DIR ) / "projects" / "MnistViz" / "leaderboard.yaml";
	}

	void saveCurrentToLeaderboard() {
		if ( !dataset.loaded ) return;
		evaluateTestSet( "SaveRank" );

		pushLog( fmt::format( "[SAVE] Saved model to leaderboard (#1 is {:.2f}%)", leaderboard.entries.front().accuracy ),
			 { 125, 235, 170 } );
	}

	void spawnMutantFromLeaderboardEntry( int parentIdx ) {
		if ( leaderboard.entries.empty() ) return;
		parentIdx	   = std::clamp( parentIdx, 0, int( leaderboard.entries.size() ) - 1 );
		const auto& parent = leaderboard.entries[ size_t( parentIdx ) ];
		if ( !leaderboard.applyEntryToNet( parentIdx, net ) ) return;

		esSearch	     = {};
		esSearch.active	     = true;
		esSearch.useGpu	     = ( gui.getInt( "mnistControls", "drpBackend" ) == 1 );
		esSearch.parentIdx   = parentIdx;
		esSearch.parentAcc   = parent.accuracy;
		esSearch.parentLr    = parent.learningRate;
		esSearch.parentMom   = parent.momentum;
		esSearch.parentDecay = parent.weightDecay;
		esSearch.parentDrop  = parent.dropoutRate;
		esSearch.parentOpt   = parent.optimizer;
		esSearch.parentSnap  = net.saveSnapshot();
		esSearch.bestSnap    = esSearch.parentSnap;
		esSearch.esSeed	     = genSeed();
		esSearch.jitterStd   = 0.0022f;
		esSearch.tStart	     = std::chrono::high_resolution_clock::now();

		int numCandidates     = std::max( 1, gui.getInt( "mnistControls", "sldEsCands" ) );
		esSearch.structTrials = ( dataset.loaded && !dataset.test.empty() ) ? std::min( numCandidates, 24 ) : 0;
		esSearch.totalJitters = ( dataset.loaded && !dataset.test.empty() && numCandidates > 1 ) ? numCandidates : 0;

		if ( dataset.loaded && !dataset.test.empty() ) {
			std::tie( esSearch.baseHits, esSearch.baseLoss ) = net.evaluateParallel( dataset.test );
		}
		esSearch.bestHits = esSearch.baseHits;
		esSearch.bestLoss = esSearch.baseLoss;

		int totalWork = esSearch.structTrials + esSearch.totalJitters;
		pushLog( fmt::format( "[ES  ] Searching... 0/{} | Best so far: {:.2f}% (Parent: {:.2f}%)", totalWork,
				      100.0f * float( esSearch.bestHits ) / float( std::max< size_t >( 1, dataset.test.size() ) ), parent.accuracy ),
			 { 130, 235, 195 } );
	}

	void finalizeEsSearch() {
		net.restoreSnapshot( esSearch.bestSnap );
		if ( esSearch.bestJitterSeed != 0u ) {
			if ( esSearch.jitterRanOnGpu ) {
				gpuNet.applyDeterministicEsJitter( net, esSearch.bestJitterSeed, esSearch.jitterStd );
			} else {
				net.perturbWeights( esSearch.jitterStd, esSearch.bestJitterSeed );
			}
		}
		gpuNet.weightsDirty = true;

		std::mt19937 rng( genSeed() );
		std::uniform_real_distribution< float > unitDist( 0.0f, 1.0f );
		std::uniform_int_distribution< int > optDist( 0, 4 );

		size_t paramEst = 0;
		for ( size_t i = 0; i + 1 < net.topology.size(); ++i )
			paramEst += size_t( net.topology[ i ] ) * net.topology[ i + 1 ];
		float sizeBias = ( paramEst < 120000u ) ? 0.0f : std::clamp( float( paramEst - 120000u ) / 600000.0f, 0.0f, 0.22f );

		optimizerType_e newOpt = esSearch.parentOpt;
		float baseLr	       = esSearch.parentLr;
		bool wideOrDeep	       = ( paramEst >= 150000u || net.layers.size() >= 4 );
		float flipChance       = ( wideOrDeep && newOpt == optimizerType_e::SGD_MOMENTUM ) ? 0.55f : 0.25f;
		if ( unitDist( rng ) < flipChance ) {
			newOpt = optimizerType_e( optDist( rng ) );
			baseLr = defaultLrForOptimizer( newOpt );
		}

		auto [ lrMin, lrMax ] = lrBoundsForOptimizer( newOpt );
		float newLr	      = std::clamp( baseLr * std::pow( 1.5f, unitDist( rng ) * 2.0f - 1.0f ), lrMin, lrMax );
		float newMom	      = std::clamp( esSearch.parentMom + ( unitDist( rng ) * 0.08f - 0.04f ), 0.50f, 0.97f );
		float newDecay	      = std::clamp( esSearch.parentDecay * std::pow( 2.0f, unitDist( rng ) * 2.0f - 1.0f ), 0.0f, 0.003f );
		float newDrop	      = ( unitDist( rng ) < 0.20f )
					    ? 0.0f
					    : std::clamp( esSearch.parentDrop + ( unitDist( rng ) * 0.12f - 0.05f ) + sizeBias * 0.15f, 0.0f, 0.45f );

		net.optimizer	 = newOpt;
		net.adamStep	 = 0;
		net.learningRate = newLr;
		net.momentum	 = newMom;
		net.weightDecay	 = newDecay;
		net.dropoutRate	 = newDrop;
		activeTopology	 = net.topology;

		trainCursor	    = 0;
		samplesSinceGraph   = 0;
		epoch		    = 0;
		totalSeen	    = 0;
		avgLoss		    = 0.0f;
		testAccuracy	    = 0.0f;
		bestRunAccuracy	    = 0.0f;
		parentBaselineAcc   = 0.0f;
		parentBaselineAcc   = esSearch.parentAcc;
		plateauRefAcc	    = 0.0f;
		stallEpochs	    = 0;
		rescueStage	    = 0;
		uploadedSampleIdx   = -1;
		epochStartTime	    = std::chrono::high_resolution_clock::now();
		currentRunTimestamp = makeNowTimestamp();
		shuffleTrainingData();

		gui.setString( "mnistControls", "txtTopo", net.topologyString() );
		gui.setInt( "mnistControls", "drpOptimizer", int( net.optimizer ) );
		gui.setInt( "mnistControls", "drpActivation", int( net.hiddenAct ) );
		gui.setFloat( "mnistControls", "sldLr", newLr );
		gui.setFloat( "mnistControls", "sldMomentum", newMom );
		gui.setFloat( "mnistControls", "sldDecay", newDecay );
		gui.setFloat( "mnistControls", "sldDropout", newDrop );

		double esMs   = std::chrono::duration< double, std::milli >( std::chrono::high_resolution_clock::now() - esSearch.tStart ).count();
		int totalWork = esSearch.structTrials + esSearch.totalJitters;
		float bestPct = 100.0f * float( esSearch.bestHits ) / float( std::max< size_t >( 1, dataset.test.size() ) );
		updateLastLog( fmt::format( "[ES  ] Done {}/{} in {:.0f}ms ({}) -> Best: {:.2f}% ({}/{})", totalWork, totalWork, esMs,
					    esSearch.jitterRanOnGpu ? "GPU" : fmt::format( "{}T", net.workerCount ), bestPct, esSearch.bestHits,
					    dataset.test.size() ),
			       { 130, 235, 195 } );

		pushLog( fmt::format( "[MUT ] Child of #{} ({:.2f}%) -> [{}]{}", esSearch.parentIdx + 1, esSearch.parentAcc, net.topologyString(),
				      esSearch.bestSummary ),
			 { 195, 165, 255 } );
		pushLog( fmt::format( "[HPRM] {} | Act: {} | LR: {:.5f} | Mom: {:.4f} | L2: {:.5f} | Drop: {:.3f}", optimizerName( net.optimizer ),
				      activationName( net.hiddenAct ), newLr, newMom, newDecay, newDrop ),
			 { 145, 215, 255 } );

		esSearch.active = false;
		if ( dataset.loaded ) evaluateTestSet( "Initial" );
	}

	void stepEsSearch() {
		if ( !esSearch.active ) return;
		if ( !dataset.loaded || dataset.test.empty() ) {
			finalizeEsSearch();
			return;
		}

		auto frameBudgetStart = std::chrono::high_resolution_clock::now();
		auto overBudget	      = [ & ]() -> bool {
			      double ms =
				  std::chrono::duration< double, std::milli >( std::chrono::high_resolution_clock::now() - frameBudgetStart ).count();
			      return ( ms >= 8.0 );
		};

		std::mt19937 rng( esSearch.esSeed ^ uint32_t( esSearch.structDone * 2654435761u + esSearch.jittersDone * 747796405u ) );
		std::uniform_real_distribution< float > unitDist( 0.0f, 1.0f );
		std::discrete_distribution< int > opDist( { 34, 24, 6, 8, 28 } );

		// Phase 1: Generate & evaluate structural mutations, keeping all viable variants in structSnaps
		if ( esSearch.structDone < esSearch.structTrials ) {
			while ( esSearch.structDone < esSearch.structTrials ) {
				int t = esSearch.structDone++;
				net.restoreSnapshot( esSearch.parentSnap );
				std::string cSum;
				int op		 = ( t == 0 ) ? 4 : opDist( rng );
				size_t numHidden = ( net.layers.size() >= 2 ) ? ( net.layers.size() - 1 ) : 0;

				if ( op == 0 && numHidden > 0 ) {
					int maxPct  = std::clamp( gui.getInt( "mnistControls", "sldPrunePct" ), 1, 50 );
					int usePct  = std::uniform_int_distribution< int >( 1, maxPct )( rng );
					int dropped = net.prunePercentageScattered( dataset.test, float( usePct ) / 100.0f, rng() );
					if ( dropped > 0 ) cSum += fmt::format( " -{}%(-{}n)", usePct, dropped );
				} else if ( op == 1 && numHidden > 0 ) {
					size_t hIdx = std::uniform_int_distribution< size_t >( 0, numHidden - 1 )( rng );
					int count   = std::uniform_int_distribution< int >( 1, 4 )( rng );
					int changed = 0;
					for ( int c = 0; c < count; ++c )
						if ( net.addNeuronToLayer( hIdx, rng ) ) changed++;
					if ( changed > 0 ) cSum += fmt::format( " L{}+{}", hIdx + 1, changed );
				} else if ( op == 2 && numHidden >= 2 ) {
					size_t hIdx = std::uniform_int_distribution< size_t >( 0, numHidden - 1 )( rng );
					if ( net.removeHiddenLayer( hIdx, rng ) ) cSum += fmt::format( " -Layer{}", hIdx + 1 );
				} else if ( op == 3 && net.layers.size() < 6 ) {
					size_t splitIdx	  = std::uniform_int_distribution< size_t >( 0, net.layers.size() - 1 )( rng );
					float skewed	  = std::pow( unitDist( rng ), 2.2f );
					uint32_t newWidth = 8u + uint32_t( std::round( skewed * 64.0f ) );
					if ( net.insertHiddenLayer( splitIdx, newWidth, rng ) ) cSum += fmt::format( " +Layer({}n)", newWidth );
				} else if ( !net.layers.empty() ) {
					size_t lIdx = std::uniform_int_distribution< size_t >( 0, net.layers.size() - 1 )( rng );
					auto& lyr   = net.layers[ lIdx ];
					float delta = std::normal_distribution< float >( 0.0f, 0.04f )( rng );
					if ( unitDist( rng ) < 0.85f && !lyr.weights.empty() ) {
						size_t wIdx = std::uniform_int_distribution< size_t >( 0, lyr.weights.size() - 1 )( rng );
						lyr.weights[ wIdx ] += delta;
						cSum += fmt::format( " W{}[{}]{:+.3f}", lIdx + 1, wIdx, delta );
					} else if ( !lyr.biases.empty() ) {
						size_t bIdx = std::uniform_int_distribution< size_t >( 0, lyr.biases.size() - 1 )( rng );
						lyr.biases[ bIdx ] += delta;
						cSum += fmt::format( " B{}[{}]{:+.3f}", lIdx + 1, bIdx, delta );
					}
				}

				auto [ cHits, cLoss ] = net.evaluateParallel( dataset.test );
				// Keep any variant that didn't collapse (> 95% of parent accuracy) as a base for jitter search
				if ( cHits + 250u >= esSearch.baseHits ) {
					esSearch.structSnaps.push_back( net.saveSnapshot() );
					esSearch.structSummaries.push_back( cSum );
				}
				if ( cHits > esSearch.bestHits || ( cHits == esSearch.bestHits && cLoss < esSearch.bestLoss ) ) {
					esSearch.bestHits    = cHits;
					esSearch.bestLoss    = cLoss;
					esSearch.bestSnap    = net.saveSnapshot();
					esSearch.bestSummary = std::move( cSum );
				}
				if ( overBudget() ) break;
			}

			if ( esSearch.structDone >= esSearch.structTrials && esSearch.structSnaps.empty() ) {
				esSearch.structSnaps.push_back( esSearch.parentSnap );
				esSearch.structSummaries.push_back( " [KeepStruct]" );
			}
		} else if ( esSearch.jittersDone < esSearch.totalJitters ) {
			// Phase 2: Distribute weight-jitter micro-batches across all retained structural variants
			while ( esSearch.jittersDone < esSearch.totalJitters ) {
				int rem		 = esSearch.totalJitters - esSearch.jittersDone;
				int microBatch	 = esSearch.useGpu ? std::min( rem, 32 ) : std::min( rem, 8 );
				uint32_t subSeed = esSearch.esSeed ^ uint32_t( esSearch.jittersDone * 977u + 131u );

				size_t sIdx = size_t( esSearch.jittersDone / std::max( 1, microBatch ) ) % esSearch.structSnaps.size();
				net.restoreSnapshot( esSearch.structSnaps[ sIdx ] );

				cpuNeuralNet_t::esResult_t subRes{};
				bool ranGpu = false;
				if ( esSearch.useGpu ) {
					subRes = gpuNet.esSearchGpu( net, dataset.test.size(), microBatch, esSearch.jitterStd, subSeed );
					ranGpu = ( subRes.bestSeed != 0u );
				}
				if ( !ranGpu ) {
					subRes =
					    net.esSearchParallel( dataset.test, 0u, dataset.test.size(), microBatch, esSearch.jitterStd, subSeed );
				}

				if ( subRes.bestSeed != 0u && ( subRes.bestHits > esSearch.bestHits ||
								( subRes.bestHits == esSearch.bestHits && subRes.bestLoss < esSearch.bestLoss ) ) ) {
					esSearch.bestHits	= subRes.bestHits;
					esSearch.bestLoss	= subRes.bestLoss;
					esSearch.bestSnap	= esSearch.structSnaps[ sIdx ];
					esSearch.bestSummary	= esSearch.structSummaries[ sIdx ];
					esSearch.bestJitterSeed = subRes.bestSeed;
					esSearch.jitterRanOnGpu = ranGpu;
				}
				esSearch.jittersDone += microBatch;
				if ( overBudget() ) break;
			}
		}

		int done      = esSearch.structDone + esSearch.jittersDone;
		int totalWork = esSearch.structTrials + esSearch.totalJitters;
		float bestPct = 100.0f * float( esSearch.bestHits ) / float( dataset.test.size() );
		updateLastLog(
		    fmt::format( "[ES  ] Searching... {}/{} | Best so far: {:.2f}% (Parent: {:.2f}%)", done, totalWork, bestPct, esSearch.parentAcc ),
		    { 130, 235, 195 } );

		if ( done >= totalWork ) {
			finalizeEsSearch();
		}
	}

	void loadSelectedFromLeaderboard() { spawnMutantFromLeaderboardEntry( leaderboard.selectedIdx ); }

	void deleteSelectedFromLeaderboard() {
		if ( leaderboard.entries.empty() ) return;
		int idx = std::clamp( leaderboard.selectedIdx, 0, int( leaderboard.entries.size() ) - 1 );
		leaderboard.entries.erase( leaderboard.entries.begin() + idx );
		leaderboard.sortEntries();
		leaderboard.saveToYaml( leaderboardPath() );
	}

	void injectWeightNoise() {
		float amp = gui.getFloat( "mnistControls", "sldNoiseAmp" );
		gpuNet.syncBackToCpu( net );
		net.perturbWeights( amp );
		gpuNet.weightsDirty = true;
		uploadedSampleIdx   = -1;
		pushLog( fmt::format( "[NOIS] Injected Gaussian weight noise (stddev = {:.3f})", amp ), { 245, 145, 165 } );
		if ( dataset.loaded ) evaluateTestSet( "Perturb" );
	}

	void drawLeaderboardWindow( win98Manager_t& gm, textLayer_t* lyr ) {
		auto* w = gm.getWindow( "mnistLeaderboardWin" );
		if ( !w || !w->visible ) return;

		const glm::vec4 wellBg{ 0.05f, 0.04f, 0.09f, 1.0f };
		const glm::vec4 hdrBg{ 0.11f, 0.09f, 0.19f, 1.0f };
		const glm::vec4 selRow{ 0.14f, 0.36f, 0.44f, 1.0f };
		const glm::vec4 face{ 0.753f, 0.753f, 0.753f, 1.0f };
		const glm::vec4 sbTrack{ 0.50f, 0.50f, 0.52f, 1.0f };

		int listX  = w->x + 12;
		int listY  = w->y + 48;
		int totalW = std::max( 160, w->w - 24 );
		int listW  = std::max( 140, totalW - 18 );
		int btnY   = w->y + w->h - 34;
		int listH  = std::max( 64, btnY - listY - 8 );

		gm.pushQuad( float( listX ), float( listY ), float( listW ), float( listH ), wellBg, 2u, w->basePickId + 60u );
		gm.pushQuad( float( listX + 2 ), float( listY + 2 ), float( listW - 4 ), 18.0f, hdrBg, 0u, w->basePickId + 60u );

		int rowsStartY	     = listY + 22;
		int visRows	     = std::max( 1, ( listH - 26 ) / 16 );
		int totalRows	     = int( leaderboard.entries.size() );
		int maxScroll	     = std::max( 0, totalRows - visRows );
		leaderboardScrollRow = std::clamp( leaderboardScrollRow, 0, maxScroll );

		int sbX = listX + listW + 2;
		gm.pushQuad( float( sbX ), float( listY ), 16.0f, float( listH ), sbTrack, 2u, w->basePickId + 65u );
		int thumbH = std::max( 20, int( float( listH ) * std::min( 1.0f, float( visRows ) / float( std::max( 1, totalRows ) ) ) ) );
		int thumbY = listY + ( maxScroll > 0 ? int( ( float( leaderboardScrollRow ) / float( maxScroll ) ) * float( listH - thumbH ) ) : 0 );
		gm.pushQuad( float( sbX ), float( thumbY ), 16.0f, float( thumbH ), face, 1u, w->basePickId + 66u );

		if ( !leaderboard.entries.empty() ) {
			leaderboard.selectedIdx = std::clamp( leaderboard.selectedIdx, 0, totalRows - 1 );
			int relSel		= leaderboard.selectedIdx - leaderboardScrollRow;
			if ( relSel >= 0 && relSel < visRows ) {
				gm.pushQuad( float( listX + 2 ), float( rowsStartY + relSel * 16 ), float( listW - 4 ), 16.0f, selRow, 0u,
					     w->basePickId + 61u );
			}
		}

		int bW = ( totalW - 12 ) / 3;
		gm.pushQuad( float( listX ), float( btnY ), float( bW ), 24.0f, face, 1u, w->basePickId + 62u );
		gm.pushQuad( float( listX + bW + 6 ), float( btnY ), float( bW ), 24.0f, face, 1u, w->basePickId + 63u );
		gm.pushQuad( float( listX + ( bW + 6 ) * 2 ), float( btnY ), float( bW ), 24.0f, face, 1u, w->basePickId + 64u );

		if ( lyr ) {
			lyr->offsetPx	= { w->x + 8, w->y + 8 };
			lyr->clipRectPx = { w->x + 2, w->y + 2, w->x + w->w - 2, w->y + w->h - 2 };
			lyr->writeString( { 1, 1 },
					  fmt::format( "Leaderboard ({} models | Auto-save >= 98.0%) [Wheel: Scroll | Click: Select]", totalRows ),
					  { 12, 12, 12 } );

			uint32_t maxCols = uint32_t( std::max( 16, ( listW - 10 ) / 8 ) );
			std::string hdr =
			    fmt::format( "{:<3} {:>6} {:>8} {:>7} {:<9} {:<14} {}", "RK", "ACC%", "LOSS", "PARAMS", "ACT", "RUN TIME", "TOPOLOGY" );
			lyr->writeString( { 1, 3 }, hdr.substr( 0, maxCols ), { 215, 190, 255 } );

			if ( leaderboard.entries.empty() ) {
				lyr->writeString( { 1, 5 }, "No saved networks yet (>=98% auto-saves, or click Save Current).", { 150, 150, 175 } );
			} else {
				for ( int r = 0; r < visRows && ( leaderboardScrollRow + r ) < totalRows; ++r ) {
					int entryIdx	    = leaderboardScrollRow + r;
					const auto& e	    = leaderboard.entries[ size_t( entryIdx ) ];
					std::string lossStr = ( e.loss > 0.0f ) ? fmt::format( "{:>8.5f}", e.loss ) : " -.-----";
					std::string pStr = ( e.paramCount >= 1000000 ) ? fmt::format( "{:.2f}M", double( e.paramCount ) / 1000000.0 )
										       : fmt::format( "{:.1f}k", double( e.paramCount ) / 1000.0 );
					std::string topoStr;
					for ( size_t ti = 0; ti < e.topology.size(); ++ti ) {
						if ( ti > 0 ) topoStr += "-";
						topoStr += std::to_string( e.topology[ ti ] );
					}
					std::string row = fmt::format( "#{:<2} {:>5.2f}% {} {:>7} {:<9} {:<14} {}", entryIdx + 1, e.accuracy, lossStr,
								       pStr, activationName( e.activation ), e.timestamp, topoStr );
					glm::ivec3 col =
					    ( entryIdx == leaderboard.selectedIdx ) ? glm::ivec3{ 255, 255, 255 } : glm::ivec3{ 165, 238, 228 };
					lyr->writeString( { 1, uint32_t( 4 + r ) }, row.substr( 0, maxCols ), col );
				}
			}

			uint32_t btnRow = uint32_t( std::max( 1, ( btnY + 4 - ( w->y + 8 ) ) / 16 ) );
			lyr->writeString( { 1, btnRow }, "Save Current", { 12, 12, 12 } );
			lyr->writeString( { uint32_t( 1 + ( bW + 6 ) / 8 ), btnRow }, "Mutant Clone", { 12, 12, 12 } );
			lyr->writeString( { uint32_t( 1 + ( ( bW + 6 ) * 2 ) / 8 ), btnRow }, "Delete", { 12, 12, 12 } );
		}
	}

	void drawInspectorWindow( win98Manager_t& gm, textLayer_t* lyr ) {
		auto* w	    = gm.getWindow( "mnistDatasetWin" );
		inspTexRect = { 0, 0, 0, 0 };
		if ( !w || !w->visible ) return;
		const glm::vec4 darkWell{ 0.06f, 0.05f, 0.10f, 1.0f };
		const glm::vec4 barTrack{ 0.16f, 0.14f, 0.24f, 1.0f };
		const glm::vec4 greenBar{ 0.35f, 0.90f, 0.58f, 1.0f };
		const glm::vec4 redBar{ 0.95f, 0.38f, 0.52f, 1.0f };
		const glm::vec4 slateBar{ 0.52f, 0.46f, 0.72f, 1.0f };
		int padX  = w->x + 12;
		int gridY = w->y + 72;
		int cell  = std::max( 6, std::min( ( w->w - 176 ) / 28, ( w->h - 92 ) / 28 ) );
		int gridW = cell * 28;
		int gridH = cell * 28;
		gm.pushQuad( float( padX - 2 ), float( gridY - 2 ), float( gridW + 4 ), float( gridH + 4 ), darkWell, 2u, w->basePickId + 10u );
		inspTexRect	  = { padX, gridY, gridW, gridH };
		const auto& split = activeGallerySplit();
		if ( !dataset.loaded || split.empty() ) return;
		testCursor	   = std::clamp( testCursor, 0, int( split.size() ) - 1 );
		const auto& sample = split[ size_t( testCursor ) ];
		uint8_t pred	   = net.predict( blendedPixels );
		auto probs	   = net.outputProbs();
		int barX0	   = padX + gridW + 12;
		int barW	   = std::max( 44, ( w->x + w->w - 14 ) - ( barX0 + 52 ) );
		for ( int d = 0; d < 10; ++d ) {
			float prob    = probs[ size_t( d ) ];
			bool isTarget = ( d == int( sample.label ) );
			bool isPred   = ( d == int( pred ) );
			int ry	      = gridY + d * 16;
			gm.pushQuad( float( barX0 + 50 ), float( ry + 2 ), float( barW ), 12.0f, barTrack, 2u, w->basePickId + 20u + uint32_t( d ) );
			if ( prob > 0.005f ) {
				glm::vec4 fillCol = isTarget ? greenBar : ( isPred ? redBar : slateBar );
				gm.pushQuad( float( barX0 + 52 ), float( ry + 4 ), float( std::max( 2, int( float( barW - 4 ) * prob ) ) ), 8.0f,
					     fillCol, 0u, w->basePickId + 20u + uint32_t( d ) );
			}
		}
		if ( lyr ) {
			lyr->offsetPx	= { w->x + 8, w->y + 8 };
			lyr->clipRectPx = { w->x + 2, w->y + 2, w->x + w->w - 2, w->y + w->h - 2 };
			lyr->writeString( { 1, 2 }, fmt::format( "{} #{}/{}", galleryUseTrain ? "Train" : "Test", testCursor + 1, split.size() ),
					  { 12, 12, 12 } );
			glm::ivec3 predCol = ( pred == sample.label ) ? glm::ivec3{ 12, 115, 45 } : glm::ivec3{ 185, 24, 48 };
			lyr->writeString( { 1, 3 }, fmt::format( "Target: {}   Pred: {} ({:.1f}%)", sample.label, pred, probs[ pred ] * 100.0f ),
					  predCol );
			uint32_t labelCol = uint32_t( std::max( 1, ( barX0 - ( w->x + 8 ) ) / 8 ) );
			for ( int d = 0; d < 10; ++d ) {
				float prob    = probs[ size_t( d ) ];
				bool isTarget = ( d == int( sample.label ) );
				bool isPred   = ( d == int( pred ) );
				glm::ivec3 tCol =
				    isTarget ? glm::ivec3{ 12, 115, 45 } : ( isPred ? glm::ivec3{ 185, 24, 48 } : glm::ivec3{ 18, 18, 22 } );
				lyr->writeString( { labelCol, uint32_t( 4 + d ) }, fmt::format( "{}:{:3.0f}%", d, prob * 100.0f ), tCol );
			}
		}
	}
	void drawTelemetryWindow( win98Manager_t& gm, textLayer_t* lyr ) {
		auto* w = gm.getWindow( "mnistTelemetryWin" );
		if ( !w || !w->visible ) return;

		const glm::vec4 wellBg{ 0.05f, 0.04f, 0.09f, 1.0f };
		const glm::vec4 gridLine{ 0.14f, 0.11f, 0.22f, 1.0f };
		const glm::vec4 lossCol{ 0.82f, 0.44f, 1.00f, 1.0f };
		const glm::vec4 accCol{ 0.16f, 0.90f, 0.84f, 1.0f };
		const glm::vec4 sbTrack{ 0.50f, 0.50f, 0.52f, 1.0f };
		const glm::vec4 sbThumb{ 0.753f, 0.753f, 0.753f, 1.0f };

		int padX   = w->x + 12;
		int graphY = w->y + 56;
		int graphW = std::max( 160, w->w - 24 );
		int graphH = 112;
		gm.pushQuad( float( padX ), float( graphY ), float( graphW ), float( graphH ), wellBg, 2u, w->basePickId + 50u );

		for ( int g = 1; g <= 3; ++g ) {
			int gy = graphY + ( graphH * g ) / 4;
			gm.pushQuad( float( padX + 2 ), float( gy ), float( graphW - 4 ), 1.0f, gridLine, 0u, w->basePickId + 50u );
		}

		int plotX0 = padX + 46;
		int plotX1 = padX + graphW - 46;
		int plotW  = std::max( 20, plotX1 - plotX0 );
		int plotY0 = graphY + 18;
		int plotY1 = graphY + graphH - 6;
		int plotH  = std::max( 16, plotY1 - plotY0 );

		float maxLoss = 0.0005f;
		for ( const auto& c : lossCandles )
			maxLoss = std::max( maxLoss, c.high * 1.12f );
		for ( float v : lossHistory )
			maxLoss = std::max( maxLoss, v * 1.12f );

		auto plotSegment = [ & ]( int x0, int y0, int x1, int y1, glm::vec4 col, float thickness ) {
			int steps = std::max( 1, std::max( std::abs( x1 - x0 ), std::abs( y1 - y0 ) ) );
			for ( int s = 0; s <= steps; ++s ) {
				float t	 = float( s ) / float( steps );
				float px = std::clamp( glm::mix( float( x0 ), float( x1 ), t ), float( plotX0 ), float( plotX1 ) );
				float py = std::clamp( glm::mix( float( y0 ), float( y1 ), t ), float( plotY0 ), float( plotY1 ) );
				gm.pushQuad( px, py, thickness, thickness, col, 0u, w->basePickId + 50u );
			}
		};

		const glm::vec4 bullQuad{ 0.12f, 0.88f, 0.42f, 0.78f }; // Saturated green: loss dropped (y1 >= y0 in screen Y)
		const glm::vec4 bearQuad{ 0.96f, 0.20f, 0.34f, 0.78f }; // Saturated red: loss rose (y1 < y0 in screen Y)

		if ( lossHistory.size() >= 2 ) {
			size_t n = lossHistory.size();
			// 1. Background layer: Saturated red/green vertical-delta quads for each step
			for ( size_t i = 0; i + 1 < n; ++i ) {
				int x0	    = plotX0 + int( ( float( i ) / float( n - 1 ) ) * float( plotW ) );
				int x1	    = plotX0 + int( ( float( i + 1 ) / float( n - 1 ) ) * float( plotW ) );
				int y0	    = plotY1 - int( std::clamp( lossHistory[ i ] / maxLoss, 0.0f, 1.0f ) * float( plotH ) );
				int y1	    = plotY1 - int( std::clamp( lossHistory[ i + 1 ] / maxLoss, 0.0f, 1.0f ) * float( plotH ) );
				bool better = ( lossHistory[ i + 1 ] <= lossHistory[ i ] );
				int qW	    = std::max( 2, std::min( plotX1 - x0, x1 - x0 ) );
				int topY    = std::clamp( std::min( y0, y1 ), plotY0, plotY1 - 4 );
				int qH	    = std::max( 4, std::abs( y1 - y0 ) );
				gm.pushQuad( float( x0 ), float( topY ), float( qW ), float( qH ), better ? bullQuad : bearQuad, 0u,
					     w->basePickId + 50u );
			}
			// 2. Foreground layer: Purple line drawn across the diagonal of each quad
			for ( size_t i = 0; i + 1 < n; ++i ) {
				int x0 = plotX0 + int( ( float( i ) / float( n - 1 ) ) * float( plotW ) );
				int x1 = plotX0 + int( ( float( i + 1 ) / float( n - 1 ) ) * float( plotW ) );
				int y0 = plotY1 - int( std::clamp( lossHistory[ i ] / maxLoss, 0.0f, 1.0f ) * float( plotH ) );
				int y1 = plotY1 - int( std::clamp( lossHistory[ i + 1 ] / maxLoss, 0.0f, 1.0f ) * float( plotH ) );
				plotSegment( x0, y0, x1, y1, lossCol, 2.0f );
			}
		}

		if ( accHistory.size() >= 1 ) {
			size_t n = accHistory.size();
			for ( size_t i = 0; i < n; ++i ) {
				float u0 = ( n > 1 ) ? ( float( i ) / float( n - 1 ) ) : 0.0f;
				int x0	 = std::clamp( plotX0 + int( u0 * float( plotW ) ), plotX0, plotX1 - 3 );
				int y0	 = std::clamp( plotY1 - int( std::clamp( accHistory[ i ] / 100.0f, 0.0f, 1.0f ) * float( plotH ) ), plotY0,
						       plotY1 - 3 );
				gm.pushQuad( float( x0 - 2 ), float( y0 - 2 ), 5.0f, 5.0f, accCol, 0u, w->basePickId + 50u );
				if ( i + 1 < n ) {
					float u1 = float( i + 1 ) / float( n - 1 );
					int x1	 = std::clamp( plotX0 + int( u1 * float( plotW ) ), plotX0, plotX1 );
					int y1 = std::clamp( plotY1 - int( std::clamp( accHistory[ i + 1 ] / 100.0f, 0.0f, 1.0f ) * float( plotH ) ),
							     plotY0, plotY1 );
					plotSegment( x0, y0, x1, y1, accCol, 2.0f );
				}
			}
		}

		int logTop = graphY + graphH + 22;
		int logH   = std::max( 64, ( w->y + w->h - 12 ) - logTop );
		int logW   = std::max( 100, graphW - 18 );
		gm.pushQuad( float( padX ), float( logTop ), float( logW ), float( logH ), wellBg, 2u, w->basePickId + 51u );

		int visRows	= std::max( 1, ( logH - 6 ) / 16 );
		int totalRows	= int( terminalLog.size() );
		int maxScroll	= std::max( 0, totalRows - visRows );
		logScrollOffset = std::clamp( logScrollOffset, 0, maxScroll );

		int sbX = padX + logW + 2;
		gm.pushQuad( float( sbX ), float( logTop ), 16.0f, float( logH ), sbTrack, 2u, w->basePickId + 52u );
		int thumbH = std::max( 20, int( float( logH ) * std::min( 1.0f, float( visRows ) / float( std::max( 1, totalRows ) ) ) ) );
		int thumbY =
		    logTop + ( maxScroll > 0 ? int( ( float( maxScroll - logScrollOffset ) / float( maxScroll ) ) * float( logH - thumbH ) ) : 0 );
		gm.pushQuad( float( sbX ), float( thumbY ), 16.0f, float( thumbH ), sbThumb, 1u, w->basePickId + 53u );

		if ( lyr ) {
			lyr->offsetPx	= { w->x + 8, w->y + 8 };
			lyr->clipRectPx = { w->x + 2, w->y + 2, w->x + w->w - 2, w->y + w->h - 2 };
			lyr->writeString(
			    { 1, 2 },
			    fmt::format( "Correct: {}/{} ({:.2f}%) | Loss: {:.4f}", lastCorrect, dataset.test.size(), testAccuracy, avgLoss ),
			    { 12, 12, 12 } );
			lyr->writeString( { 2, 3 }, fmt::format( "{:.4f} [Loss]", maxLoss ), { 205, 130, 255 } );
			std::string accLbl = fmt::format( "[Acc] {:.2f}%", testAccuracy );
			uint32_t rightCol  = uint32_t( std::max( 16, ( padX + graphW - int( accLbl.size() ) * 8 - 4 - ( w->x + 8 ) ) / 8 ) );
			lyr->writeString( { rightCol, 3 }, accLbl, { 75, 235, 225 } );
			lyr->writeString( { 2, 9 }, "0.0", { 165, 160, 185 } );
			lyr->writeString( { rightCol + 6, 9 }, "0%", { 165, 160, 185 } );

			uint32_t logHdrRow = uint32_t( std::max( 1, ( graphY + graphH + 4 - ( w->y + 8 ) ) / 16 ) );
			lyr->writeString(
			    { 1, logHdrRow },
			    fmt::format( "Training Log (Ep {} | Seen {} | {:.0f} img/s) [Wheel: Scroll]", epoch, totalSeen, samplesPerSec ),
			    { 12, 12, 12 } );

			uint32_t firstTextRow = uint32_t( std::max( 1, ( logTop + 4 - ( w->y + 8 ) ) / 16 ) );
			uint32_t maxCols      = uint32_t( std::max( 8, ( logW - 8 ) / 8 ) );
			int endIdx	      = totalRows - logScrollOffset;
			int startIdx	      = std::max( 0, endIdx - visRows );
			for ( int r = 0; r < visRows && ( startIdx + r ) < endIdx; ++r ) {
				const auto& entry = terminalLog[ size_t( startIdx + r ) ];
				lyr->writeString( { 1, firstTextRow + uint32_t( r ) }, entry.text.substr( 0, maxCols ), entry.color );
			}
		}
	}

	void drawGalleryWindow( win98Manager_t& gm, textLayer_t* lyr ) {
		gpuNet.syncBackToCpu( net );
		auto* w = gm.getWindow( "mnistGalleryWin" );
		if ( !w || !w->visible ) return;
		const glm::vec4 wellBg{ 0.05f, 0.04f, 0.09f, 1.0f };
		const glm::vec4 selFrame{ 1.00f, 0.85f, 0.25f, 1.0f };
		const glm::vec4 okFrame{ 0.25f, 0.78f, 0.45f, 1.0f };
		const glm::vec4 errFrame{ 0.88f, 0.28f, 0.42f, 1.0f };
		const glm::vec4 sbTrack{ 0.50f, 0.50f, 0.52f, 1.0f };
		const glm::vec4 sbThumb{ 0.753f, 0.753f, 0.753f, 1.0f };
		int gridX0 = w->x + 10;
		int gridY0 = w->y + 48;
		int gridW  = std::max( 64, w->w - 36 );
		int gridH  = std::max( 64, w->h - 60 );
		gm.pushQuad( float( gridX0 ), float( gridY0 ), float( gridW ), float( gridH ), wellBg, 2u, w->basePickId + 30u );
		const auto& split = activeGallerySplit();
		if ( !dataset.loaded || split.empty() ) return;
		constexpr int SCALE = 2;
		constexpr int TILE  = 28 * SCALE + 6;
		int cols	    = std::max( 1, ( gridW - 6 ) / TILE );
		int rowsVis	    = std::max( 1, ( gridH - 6 ) / TILE );
		int totalRows	    = ( int( split.size() ) + cols - 1 ) / cols;
		int maxScroll	    = std::max( 0, totalRows - rowsVis );
		galleryScrollRow    = std::clamp( galleryScrollRow, 0, maxScroll );
		int sbX		    = gridX0 + gridW + 2;
		gm.pushQuad( float( sbX ), float( gridY0 ), 16.0f, float( gridH ), sbTrack, 2u, w->basePickId + 31u );
		int thumbH = std::max( 24, int( float( gridH ) * std::min( 1.0f, float( rowsVis ) / float( std::max( 1, totalRows ) ) ) ) );
		int thumbY = gridY0 + ( maxScroll > 0 ? int( ( float( galleryScrollRow ) / float( maxScroll ) ) * float( gridH - thumbH ) ) : 0 );
		gm.pushQuad( float( sbX ), float( thumbY ), 16.0f, float( thumbH ), sbThumb, 1u, w->basePickId + 32u );
		for ( int r = 0; r < rowsVis; ++r ) {
			for ( int c = 0; c < cols; ++c ) {
				int idx = ( galleryScrollRow + r ) * cols + c;
				if ( idx >= int( split.size() ) ) break;
				const auto& sample  = split[ size_t( idx ) ];
				uint8_t pred	    = net.predict( sample.pixels );
				int tx		    = gridX0 + 4 + c * TILE;
				int ty		    = gridY0 + 4 + r * TILE;
				glm::vec4 borderCol = ( idx == testCursor ) ? selFrame : ( pred == sample.label ? okFrame : errFrame );
				gm.pushQuad( float( tx ), float( ty ), float( 28 * SCALE + 4 ), float( 28 * SCALE + 4 ), borderCol, 0u,
					     w->basePickId + 40u );
				gm.pushQuad( float( tx + 2 ), float( ty + 2 ), float( 28 * SCALE ), float( 28 * SCALE ), wellBg, 0u,
					     w->basePickId + 40u );
				for ( int py = 0; py < 28; ++py ) {
					for ( int px = 0; px < 28; ++px ) {
						float v = sample.pixels[ size_t( py * 28 + px ) ];
						if ( v > 0.08f ) {
							gm.pushQuad( float( tx + 2 + px * SCALE ), float( ty + 2 + py * SCALE ), float( SCALE ),
								     float( SCALE ), { v, v, v * 1.05f, 1.0f }, 0u, w->basePickId + 40u );
						}
					}
				}
			}
		}
		if ( lyr ) {
			lyr->offsetPx	= { w->x + 8, w->y + 8 };
			lyr->clipRectPx = { w->x + 2, w->y + 2, w->x + w->w - 2, w->y + w->h - 2 };
			int firstIdx	= galleryScrollRow * cols + 1;
			int lastIdx	= std::min< int >( int( split.size() ), ( galleryScrollRow + rowsVis ) * cols );
			lyr->writeString( { 1, 1 },
					  fmt::format( "{} Sheet: {}-{} of {}  [Wheel: Scroll | Click: Inspect]", galleryUseTrain ? "Train" : "Test",
						       firstIdx, lastIdx, split.size() ),
					  { 12, 12, 12 } );
		}
	}
	static void drawNearestSubrect( VkCommandBuffer cmd ) { vkCmdDraw( cmd, 6, 1, 0, 0 ); }
	void drawAdditiveLinesCmd( VkCommandBuffer cmd ) { vkCmdDraw( cmd, addLineCount, 1, 0, 0 ); }
	resource_t getActiveAddLineBuffer() { return ( resource_t( addLineBuffers[ addLineSlot ].buffer ) ); }
	void renderPostGui( VkCommandBuffer cmd, frameData_t& fd ) {
		( void )fd;
		if ( terminal.active || digitTexId == bindless::INVALID_HANDLE || inspTexRect.z <= 2 || inspTexRect.w <= 2 ) return;
		if ( auto* pipe = pipelines.get( "Mnist_NearestTex" ) ) {
			if ( pipe->layout != VK_NULL_HANDLE ) {
				vkCmdBindDescriptorSets( cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe->layout, 0, 1, &bindless.descriptorSet, 0,
							 nullptr );
			}
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL );
			float sw		   = float( std::max( 1u, drawExtent.width ) );
			float sh		   = float( std::max( 1u, drawExtent.height ) );
			uint32_t u0		   = uint32_t( std::clamp( float( inspTexRect.x ) / sw, 0.0f, 1.0f ) * 65535.0f );
			uint32_t v0		   = uint32_t( std::clamp( float( inspTexRect.y ) / sh, 0.0f, 1.0f ) * 65535.0f );
			uint32_t u1		   = uint32_t( std::clamp( float( inspTexRect.x + inspTexRect.z ) / sw, 0.0f, 1.0f ) * 65535.0f );
			uint32_t v1		   = uint32_t( std::clamp( float( inspTexRect.y + inspTexRect.w ) / sh, 0.0f, 1.0f ) * 65535.0f );
			pipe->pushConstants.param0 = digitTexId;
			pipe->pushConstants.param1 = u1 | ( v1 << 16u );
			pipe->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, u0 | ( v0 << 16u ), uint32_t( vkCtx.frameNumber ) );
			vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
		}
	}
	void onInit() override {
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s ) {
			ensureAddLineCapacity( s, 16384u );
		}
		rasterConfig_t texCfg{};
		texCfg.name	      = "Mnist_NearestTex";
		texCfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/MnistViz/shaders/mnistTex.vert";
		texCfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/MnistViz/shaders/mnistTex.frag";
		texCfg.drawImage      = &drawImage;
		texCfg.depthImage     = &depthImage;
		texCfg.depthTest = texCfg.depthWrite = false;
		texCfg.dispatch			     = &mnistVizApp_t::drawNearestSubrect;
		pipelines.add( texCfg );
		computeConfig_t relaxCfg{};
		relaxCfg.name	     = "Mnist_GpuRelaxLayers";
		relaxCfg.shaderPath  = PROJECT_ROOT_DIR "/projects/MnistViz/shaders/mlpRelax.comp";
		relaxCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, []() { return resource_t(); } } };
		pipelines.add( relaxCfg );

		rasterConfig_t lineCfg{};
		lineCfg.name	       = "Mnist_AdditiveLines";
		lineCfg.shaderPathVert = PROJECT_ROOT_DIR "/shaders/core/lineList.vert";
		lineCfg.shaderPathFrag = PROJECT_ROOT_DIR "/shaders/core/lineList.frag";
		lineCfg.drawImage      = &drawImage;
		lineCfg.pickImage      = &pickImage;
		lineCfg.depthImage     = &depthImage;
		lineCfg.topology       = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
		lineCfg.blendMode      = blendMode_t::ADDITIVE;
		lineCfg.depthTest      = false;
		lineCfg.depthWrite     = false;
		lineCfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, std::bind( &mnistVizApp_t::getActiveAddLineBuffer, this ) } };
		lineCfg.dispatch    = std::bind( &mnistVizApp_t::drawAdditiveLinesCmd, this, std::placeholders::_1 );
		pipelines.add( lineCfg );
		std::filesystem::path dataDir = std::filesystem::path( PROJECT_ROOT_DIR ) / ".." / "MNIST";
		if ( dataset.loadFromDirectory( dataDir ) ) {
			VIOLET_LOG( "Loaded MNIST: {} train, {} test samples", dataset.train.size(), dataset.test.size() );
		} else {
			VIOLET_WARN( "MNIST files not found in {}", dataDir.generic_string() );
		}
		gpuNet.init( &vkCtx, &pipelines, dataset );
		resetNetwork();
		if ( !dataset.loaded ) {
			pushLog( fmt::format( "[ERR ] Failed to load IDX files from {}", dataDir.generic_string() ), { 255, 110, 145 } );
		} else {
			pushLog( fmt::format( "[DATA] Loaded {} train & {} test images (28x28)", dataset.train.size(), dataset.test.size() ),
				 { 130, 225, 245 } );
		}
		win98Window_t ctrlWin{};
		ctrlWin.id    = "mnistControls";
		ctrlWin.title = "MNIST CPU Neural Net";
		ctrlWin.x     = 16;
		ctrlWin.y     = 16;
		ctrlWin.w     = 360;
		win98Element_t devDrop{};
		devDrop.id	= "drpBackend";
		devDrop.label	= "Compute Backend";
		devDrop.type	= win98ElemType_e::DROPDOWN;
		devDrop.iVal	= 0;
		devDrop.options = { "CPU (AVX2 Threads)", "GPU (Vulkan Compute)" };

		win98Element_t optDrop{};
		optDrop.id	= "drpOptimizer";
		optDrop.label	= "Optimizer";
		optDrop.type	= win98ElemType_e::DROPDOWN;
		optDrop.iVal	= 0;
		optDrop.options = { "SGD + Momentum", "AdamW", "Nesterov", "RMSprop", "Lion" };

		win98Element_t actDrop{};
		actDrop.id	= "drpActivation";
		actDrop.label	= "Hidden Activation";
		actDrop.type	= win98ElemType_e::DROPDOWN;
		actDrop.iVal	= 0;
		actDrop.options = { "ReLU", "Leaky ReLU", "Tanh", "Sigmoid", "GELU" };

		ctrlWin.elements = {
		    { "chkTrain", "Run Neural Net Training", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, false },
		    devDrop,
		    { "chkAutoCycle", "Cycle Preview Digit (2.5s)", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, false },
		    { "chkAutoAssist", "Auto-Converge Assist", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, true },
		    { "chkAugment", "Shift/Rotate Augmentation", "", win98ElemType_e::CHECKBOX, 0, 0, 0, 0, 1, 0, 0, 10, true },
		    { "sldEsCands", "ES Jitter Candidates", "", win98ElemType_e::SLIDER_INT, 0, 0, 2500.0f, 100.0f, 10000.0f, 2500 },
		    { "sldMaxEpochs", "Max Epochs / Run", "", win98ElemType_e::SLIDER_INT, 0, 0, 10.0f, 10.0f, 10000.0f, 10 },
		    { "sldBatch", "Samples / Frame", "", win98ElemType_e::SLIDER_INT, 0, 0, 512.0f, 1.0f, 4 * 2048.0f, 512 },
		    { "sldThreads", "Worker Threads", "", win98ElemType_e::SLIDER_INT, 0, 0,
		      float( std::max( 1u, std::min( 16u, std::thread::hardware_concurrency() ) ) ), 1.0f,
		      float( std::max( 1u, std::thread::hardware_concurrency() ) ),
		      int( std::max( 1u, std::min( 16u, std::thread::hardware_concurrency() ) ) ) },
		    optDrop,
		    actDrop,
		    { "sldLr", "Learning Rate", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.032f, 0.0001f, 0.08f },
		    { "sldMomentum", "Momentum / Beta1", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.90f, 0.00f, 0.99f },
		    { "sldDecay", "L2 Weight Decay", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.0001f, 0.0f, 0.005f },
		    { "sldDropout", "Hidden Dropout", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.0f, 0.0f, 0.55f },
		    { "sldLineBright", "Connection Brightness", "", win98ElemType_e::SLIDER_FLOAT, 0, 0, 0.45f, 0.0f, 1.00f },
		    { "lblTopo", "Layer Topology (784, ..., 10):", "", win98ElemType_e::LABEL, 0 },
		    { "txtTopo", "Topology", "", win98ElemType_e::TEXT_INPUT, 0, 0, 0, 0, 1, 0, 0, 10, false, false, "784, 256, 10" },
		    { "btnApplyTopo", "Apply Topology & Reset", "", win98ElemType_e::BUTTON, 0 },
		    { "btnRandTopo", "Random Topology & Reset", "", win98ElemType_e::BUTTON, 0 },
		    { "sldPrunePct", "Prune Amount (%)", "", win98ElemType_e::SLIDER_INT, 0, 0, 10.0f, 1.0f, 40.0f, 10 },
		    { "btnPruneWeak", "Prune Weakest (%) Scattered", "", win98ElemType_e::BUTTON, 0 },
		    { "btnToggleSplit", "Switch Gallery: Test / Train", "", win98ElemType_e::BUTTON, 0 } };
		const auto& addedCtrl = gui.addWindow( std::move( ctrlWin ) );
		gui.bindButton( "mnistControls", "btnApplyTopo", std::bind( &mnistVizApp_t::applyTopologyFromUi, this ) );
		gui.bindButton( "mnistControls", "btnRandTopo", std::bind( &mnistVizApp_t::randomizeTopology, this ) );
		gui.bindButton( "mnistControls", "btnPruneWeak", std::bind( &mnistVizApp_t::pruneWeakestNeuronsNow, this ) );
		gui.bindButton( "mnistControls", "btnToggleSplit", std::bind( &mnistVizApp_t::toggleGallerySplit, this ) );
		gui.bindButton( "mnistControls", "btnPerturb", std::bind( &mnistVizApp_t::injectWeightNoise, this ) );
		if ( leaderboard.loadFromYaml( leaderboardPath() ) ) {
			pushLog( fmt::format( "[YAML] Loaded {} models from leaderboard.yaml (Top-50 Cutoff: {:.2f}%)", leaderboard.entries.size(),
					      leaderboard.cachedMinAcc ),
				 { 130, 225, 245 } );
		}
		win98Window_t inspWin{};
		inspWin.id	      = "mnistDatasetWin";
		inspWin.title	      = "MNIST Sample & Softmax Inspector";
		inspWin.x	      = 16;
		inspWin.y	      = addedCtrl.y + addedCtrl.h + 12;
		inspWin.w	      = 380;
		inspWin.h	      = 288;
		inspWin.minW	      = 350;
		inspWin.minH	      = 280;
		inspWin.resizable     = true;
		inspWin.dragTitleOnly = true;
		inspWin.customDraw    = std::bind( &mnistVizApp_t::drawInspectorWindow, this, std::placeholders::_1, std::placeholders::_2 );
		gui.addWindow( std::move( inspWin ) );
		win98Window_t galWin{};
		galWin.id	     = "mnistGalleryWin";
		galWin.title	     = "MNIST Dataset 28x28 Image Sheet";
		galWin.x	     = 410;
		galWin.y	     = 16;
		galWin.w	     = 490;
		galWin.h	     = 360;
		galWin.minW	     = 340;
		galWin.minH	     = 220;
		galWin.resizable     = true;
		galWin.dragTitleOnly = true;
		galWin.customDraw    = std::bind( &mnistVizApp_t::drawGalleryWindow, this, std::placeholders::_1, std::placeholders::_2 );
		gui.addWindow( std::move( galWin ) );
		win98Window_t teleWin{};
		teleWin.id	      = "mnistTelemetryWin";
		teleWin.title	      = "Loss Graph & Training Log";
		teleWin.x	      = 410;
		teleWin.y	      = 388;
		teleWin.w	      = 490;
		teleWin.h	      = 360;
		teleWin.minW	      = 360;
		teleWin.minH	      = 260;
		teleWin.resizable     = true;
		teleWin.dragTitleOnly = true;
		teleWin.customDraw    = std::bind( &mnistVizApp_t::drawTelemetryWindow, this, std::placeholders::_1, std::placeholders::_2 );
		gui.addWindow( std::move( teleWin ) );
		win98Window_t lbWin{};
		lbWin.id	    = "mnistLeaderboardWin";
		lbWin.title	    = "Network Leaderboard (YAML)";
		lbWin.x		    = 912;
		lbWin.y		    = 16;
		lbWin.w		    = 720;
		lbWin.h		    = 360;
		lbWin.minW	    = 340;
		lbWin.minH	    = 200;
		lbWin.resizable	    = true;
		lbWin.dragTitleOnly = true;
		lbWin.customDraw    = std::bind( &mnistVizApp_t::drawLeaderboardWindow, this, std::placeholders::_1, std::placeholders::_2 );
		gui.addWindow( std::move( lbWin ) );
		gui.postRender = std::bind( &mnistVizApp_t::renderPostGui, this, std::placeholders::_1, std::placeholders::_2 );
		if ( text.fonts.count( "term" ) ) {
			text.addLayer( "mnistNodeLabels", "term", { 0, 0 }, 15 );
		}
	}
	void handleTopologyNumericInput() {
		if ( gui.focusedInput != "txtTopo" || terminal.active ) return;
		auto* el = gui.findElem( "mnistControls", "txtTopo" );
		if ( !el ) return;
		const char* digits = "0123456789";
		for ( int d = 0; d < 10; ++d ) {
			if ( input.getState4( keyName_t( KEY_0 + d ) ) == KEYSTATE_RISING ) el->sVal.push_back( digits[ d ] );
			if ( input.getState4( keyName_t( KEY_KP_1 + ( ( d + 9 ) % 10 ) ) ) == KEYSTATE_RISING ) el->sVal.push_back( digits[ d ] );
		}
		if ( input.getState4( KEY_COMMA ) == KEYSTATE_RISING ) el->sVal.push_back( ',' );
		if ( input.getState4( KEY_ENTER ) == KEYSTATE_RISING || input.getState4( KEY_KP_ENTER ) == KEYSTATE_RISING ) {
			gui.focusedInput.clear();
			applyTopologyFromUi();
		}
	}
	bool isMouseOverAnyWin98( ivec2 mp ) const {
		for ( const auto& w : gui.windows ) {
			if ( w.visible && mp.x >= w.x && mp.x < w.x + w.w && mp.y >= w.y && mp.y < w.y + w.h ) return ( true );
		}
		return ( false );
	}
	void onUpdate( float dt ) override {
		handleTopologyNumericInput();
		if ( dataset.loaded ) {
			net.learningRate = gui.getFloat( "mnistControls", "sldLr" );
			net.momentum	 = gui.getFloat( "mnistControls", "sldMomentum" );
			net.weightDecay	 = gui.getFloat( "mnistControls", "sldDecay" );
			auto nextAct	 = activationType_e( std::clamp( gui.getInt( "mnistControls", "drpActivation" ), 0, 4 ) );
			if ( nextAct != net.hiddenAct ) {
				net.hiddenAct = nextAct;
				pushLog( fmt::format( "[HPRM] Switched hidden activation to {}", activationName( net.hiddenAct ) ),
					 { 145, 215, 255 } );
			}
			bool isTraining = ( gui.getInt( "mnistControls", "chkTrain" ) != 0 );
			int batchSize	= std::max( 1, gui.getInt( "mnistControls", "sldBatch" ) );
			net.workerCount = uint32_t( std::max( 1, gui.getInt( "mnistControls", "sldThreads" ) ) );
			if ( esSearch.active ) {
				stepEsSearch();
			} else if ( isTraining ) {
				size_t prevStep = trainCursor / 15000;
				avgLoss		= net.trainBatch( dataset.train, trainCursor, size_t( batchSize ), trainIndices );
				trainCursor += size_t( batchSize );
				totalSeen += uint64_t( batchSize );
				samplesPerSec = ( dt > 1e-5f ) ? ( float( batchSize ) / dt ) : 0.0f;
				if ( trainCursor >= dataset.train.size() ) {
					auto now       = std::chrono::high_resolution_clock::now();
					double elapsed = std::chrono::duration< double >( now - epochStartTime ).count();
					epochStartTime = now;
					trainCursor %= dataset.train.size();
					epoch++;
					shuffleTrainingData();
					pushLog( fmt::format( "[DONE] Epoch {:02d} finished in {:.2f}s ({}T)", epoch, elapsed, net.workerCount ),
						 { 245, 200, 110 } );
					evaluateTestSet( fmt::format( "Epoch {:02d}", epoch ) );
					applyConvergenceAssist();
					if ( gui.getInt( "mnistControls", "chkAutoAssist" ) != 0 ) {
						float curLr = gui.getFloat( "mnistControls", "sldLr" );
						gui.setFloat( "mnistControls", "sldLr", std::max( 0.0001f, curLr * 0.94f ) );
					}
					uint32_t maxEp = uint32_t( std::max( 10, gui.getInt( "mnistControls", "sldMaxEpochs" ) ) );
					if ( epoch >= maxEp ) {
						pushLog( fmt::format( "[MAX ] Reached {} epochs - randomizing architecture & hyperparams...", maxEp ),
							 { 245, 200, 110 } );
						randomizeRunAndHyperparams();
					}
					prevStep = 0;
				}
				samplesSinceGraph += size_t( batchSize );
				if ( samplesSinceGraph >= 250 ) {
					samplesSinceGraph = 0;
					float smoothLoss  = lossHistory.empty() ? avgLoss : ( 0.75f * lossHistory.back() + 0.25f * avgLoss );
					lossHistory.push_back( smoothLoss );
					if ( lossHistory.size() > MAX_HISTORY ) lossHistory.erase( lossHistory.begin() );
				}
				size_t currStep = trainCursor / 15000;
				if ( currStep > prevStep && trainCursor > 0 ) {
					evaluateTestSet( fmt::format( "Ep{:02d} {:2d}k", epoch + 1, trainCursor / 1000 ) );
					pushLog( fmt::format( "[STEP] Ep {:02d} | {:5d}/{} | Loss: {:.4f} | {:.0f} img/s ({}T)", epoch + 1,
							      trainCursor, dataset.train.size(), avgLoss, samplesPerSec, net.workerCount ),
						 { 145, 215, 255 } );
				}
			}
			const auto& split = activeGallerySplit();
			if ( !terminal.active && !split.empty() && gui.focusedInput.empty() ) {
				ivec2 mp    = input.getMousePos();
				float wy    = input.getMouseWheel().y;
				auto* gWin  = gui.getWindow( "mnistGalleryWin" );
				auto* dWin  = gui.getWindow( "mnistDatasetWin" );
				auto* tWin  = gui.getWindow( "mnistTelemetryWin" );
				bool overGw = gWin && gWin->visible && mp.x >= gWin->x && mp.x < gWin->x + gWin->w && mp.y >= gWin->y &&
					      mp.y < gWin->y + gWin->h;
				bool overDw = dWin && dWin->visible && mp.x >= dWin->x && mp.x < dWin->x + dWin->w && mp.y >= dWin->y &&
					      mp.y < dWin->y + dWin->h;
				bool overTw = tWin && tWin->visible && mp.x >= tWin->x && mp.x < tWin->x + tWin->w && mp.y >= tWin->y &&
					      mp.y < tWin->y + tWin->h;
				auto* lWin  = gui.getWindow( "mnistLeaderboardWin" );
				bool overLw = lWin && lWin->visible && mp.x >= lWin->x && mp.x < lWin->x + lWin->w && mp.y >= lWin->y &&
					      mp.y < lWin->y + lWin->h;
				if ( overLw ) {
					if ( wy != 0.0f ) {
						int step = input.shiftHeld() ? 6 : 2;
						leaderboardScrollRow -= int( std::round( wy * float( step ) ) );
					}
					if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING ) {
						int listX  = lWin->x + 12;
						int listY  = lWin->y + 48;
						int totalW = std::max( 160, lWin->w - 24 );
						int listW  = std::max( 140, totalW - 18 );
						int btnY   = lWin->y + lWin->h - 34;
						int listH  = std::max( 64, btnY - listY - 8 );
						int bW	   = ( totalW - 12 ) / 3;
						if ( mp.y >= listY + 22 && mp.y < listY + listH && mp.x < listX + listW &&
						     !leaderboard.entries.empty() ) {
							int row	   = ( mp.y - ( listY + 22 ) ) / 16;
							int picked = leaderboardScrollRow + row;
							if ( row >= 0 && picked >= 0 && picked < int( leaderboard.entries.size() ) )
								leaderboard.selectedIdx = picked;
						} else if ( mp.y >= btnY && mp.y < btnY + 24 ) {
							if ( mp.x >= listX && mp.x < listX + bW )
								saveCurrentToLeaderboard();
							else if ( mp.x >= listX + bW + 6 && mp.x < listX + bW * 2 + 6 )
								loadSelectedFromLeaderboard();
							else if ( mp.x >= listX + ( bW + 6 ) * 2 && mp.x < listX + totalW )
								deleteSelectedFromLeaderboard();
						}
					}
				}
				if ( overGw ) {
					constexpr int TILE = 28 * 2 + 6;
					int gridX0	   = gWin->x + 10;
					int gridY0	   = gWin->y + 48;
					int gridW	   = std::max( 64, gWin->w - 36 );
					int gridH	   = std::max( 64, gWin->h - 60 );
					int cols	   = std::max( 1, ( gridW - 6 ) / TILE );
					if ( wy != 0.0f ) {
						int step = input.shiftHeld() ? 10 : 2;
						galleryScrollRow -= int( std::round( wy * float( step ) ) );
					}
					if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING && mp.x >= gridX0 + 4 && mp.x < gridX0 + gridW &&
					     mp.y >= gridY0 + 4 && mp.y < gridY0 + gridH ) {
						int col	   = ( mp.x - ( gridX0 + 4 ) ) / TILE;
						int row	   = ( mp.y - ( gridY0 + 4 ) ) / TILE;
						int picked = ( galleryScrollRow + row ) * cols + col;
						if ( col >= 0 && col < cols && picked >= 0 && picked < int( split.size() ) ) {
							testCursor = picked;
						}
					}
				} else if ( overDw && wy != 0.0f ) {
					int mult = input.shiftHeld() ? 10 : 1;
					wheelAccum -= wy * float( mult );
					int steps = int( wheelAccum );
					if ( steps != 0 ) {
						wheelAccum -= float( steps );
						stepTestCursor( steps );
					}
				} else if ( overTw && wy != 0.0f ) {
					int step = input.shiftHeld() ? 8 : 2;
					logScrollOffset += int( std::round( wy * float( step ) ) );
				} else if ( !isMouseOverAnyWin98( mp ) ) {
					if ( input.getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_ON ) {
						vec2 delta = input.getMouseDelta();
						nodeYaw -= delta.x * 0.008f;
						nodePitch = std::clamp( nodePitch - delta.y * 0.008f, -1.35f, 1.35f );
					}
					if ( input.getState4( MOUSE_BUTTON_RIGHT ) == KEYSTATE_ON ) {
						vec2 delta = input.getMouseDelta();
						nodePan += glm::vec2( delta.x, delta.y ) * 0.0022f;
					}
					if ( wy != 0.0f ) {
						nodeScale = std::clamp( nodeScale * std::pow( 1.12f, wy ), 0.35f, 2.5f );
					}
					if ( input.getState4( KEY_R ) == KEYSTATE_RISING ) {
						nodeYaw	  = 0.42f;
						nodePitch = 0.16f;
						nodeScale = 1.0f;
						nodePan	  = glm::vec2( 0.24f, 0.05f );
					}
				}
				if ( input.getState4( KEY_RIGHT ) == KEYSTATE_RISING ) stepTestCursor( input.shiftHeld() ? 10 : 1 );
				if ( input.getState4( KEY_LEFT ) == KEYSTATE_RISING ) stepTestCursor( input.shiftHeld() ? -10 : -1 );
			}
			if ( gui.getInt( "mnistControls", "chkAutoCycle" ) != 0 ) {
				cycleTimer += dt;
				if ( cycleTimer >= 2.5f ) {
					cycleTimer = 0.0f;
					fadeBlend  = 0.0f;
					stepTestCursor( 1 );
				}
			} else {
				cycleTimer = 0.0f;
			}
			updateBlendedPixels( dt );
			syncDigitTexture();
			buildNetworkGeometry();
			updateOutputLabels();
		}
	}
	void onRecord( VkCommandBuffer cmd ) override {
		gpuNet.recordBatch( cmd );
		if ( auto* rp = pipelines.get( "Mnist_GpuRelaxLayers" ) ) {
			for ( size_t l = 1; l + 1 < layerNodeBufs.size() && l < net.topology.size(); ++l ) {
				uint32_t cnt = net.topology[ l ];
				if ( cnt <= 1u || layerNodeBufs[ l ].buffer == VK_NULL_HANDLE ) continue;
				rp->descriptors[ 0 ].get  = [ buf = layerNodeBufs[ l ].buffer ]() { return resource_t( buf ); };
				rp->descriptors[ 0 ].size = size_t( cnt ) * sizeof( glm::vec4 );
				uint32_t discBits	  = 0u;
				float discR		  = ( l < layerDiscRadii.size() ) ? layerDiscRadii[ l ] : 0.15f;
				std::memcpy( &discBits, &discR, sizeof( uint32_t ) );
				rp->pushConstants.param0 = discBits;
				rp->computeCfg.dispatch	 = []( VkCommandBuffer c ) { vkCmdDispatch( c, 1, 1, 1 ); };
				rp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, cnt, uint32_t( vkCtx.frameNumber ) );
			}
		}
		VkClearColorValue bg{ { 0.018f, 0.036f, 0.048f, 1.0f } };
		VkClearDepthStencilValue clearDepth{ 0.0f, 0 };
		auto colorRange = vk::subresourceRange( VK_IMAGE_ASPECT_COLOR_BIT );
		auto depthRange = vk::subresourceRange( VK_IMAGE_ASPECT_DEPTH_BIT );
		vk::syncImage( cmd, drawImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL );
		vk::syncImage( cmd, depthImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true );
		vkCmdClearColorImage( cmd, drawImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &bg, 1, &colorRange );
		vkCmdClearDepthStencilImage( cmd, depthImage.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearDepth, 1, &depthRange );
		spheres.render( cmd, vkCtx.currentFrame().descriptors, drawExtent, 0xFFFFFFFFu, uint32_t( vkCtx.frameNumber ) );
		if ( addLineCount >= 2 ) {
			if ( auto* lp = pipelines.get( "Mnist_AdditiveLines" ) ) {
				lp->pushConstants.param0 = drawExtent.width;
				lp->pushConstants.param1 = drawExtent.height;
				lp->invoke( cmd, vkCtx.device, vkCtx.currentFrame().descriptors, genSeed(), uint32_t( vkCtx.frameNumber ) );
			}
		}
		vk::transitionImage( cmd, drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}
	void onShutdown() override {
		gpuNet.shutdown();
		for ( auto& b : layerNodeBufs )
			if ( b.buffer != VK_NULL_HANDLE ) vkCtx.destroyBuffer( b );
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s ) {
			if ( addLineBuffers[ s ].buffer != VK_NULL_HANDLE ) {
				vkCtx.destroyBuffer( addLineBuffers[ s ] );
				addLineBuffers[ s ] = {};
			}
		}
	}
};
} // namespace
VIOLET_REGISTER_PROJECT( "MNIST Visualizer", "CPU MLP training & digit classification visualizer", "assets/folderIcon.png", mnistVizApp_t,
			 "projects/MnistViz/mnistViz.cpp", "projects/MnistViz/cpuNeuralNet.h", "projects/MnistViz/mnistDataset.h",
			 "projects/MnistViz/shaders/mnistTex.vert", "projects/MnistViz/shaders/mnistTex.frag",
			 "projects/MnistViz/shaders/mlpTrain.comp", "projects/MnistViz/shaders/mlpReduce.comp",
			 "projects/MnistViz/shaders/mlpEsEval.comp", "projects/MnistViz/shaders/mlpRelax.comp" );
