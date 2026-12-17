// =============================================================================
// mnistLeaderboard.h - Objective YAML Network & Hyperparameter Leaderboard
// =============================================================================
#ifndef MNISTLEADERBOARD_H
#define MNISTLEADERBOARD_H

#include "cpuNeuralNet.h"
#include <algorithm>
#include <charconv>
#include <ctime>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

struct savedModelEntry_t {
	float dropoutRate = 0.0f;
	std::string name;
	std::string timestamp;
	float accuracy		    = 0.0f;
	float loss		    = 0.0f;
	uint32_t correct	    = 0;
	uint32_t total		    = 0;
	uint32_t epoch		    = 0;
	size_t paramCount	    = 0;
	float learningRate	    = 0.015f;
	float momentum		    = 0.90f;
	float weightDecay	    = 0.0001f;
	activationType_e activation = activationType_e::RELU;
	optimizerType_e optimizer   = optimizerType_e::SGD_MOMENTUM;
	std::vector< uint32_t > topology;
	std::vector< std::vector< float > > layerWeights;
	std::vector< std::vector< float > > layerBiases;
};

struct mnistLeaderboard_t {
	std::vector< savedModelEntry_t > entries;
	int selectedIdx = 0;

	static std::vector< float > parseFloatArray( const std::string& line ) {
		std::vector< float > vals;
		size_t lb = line.find( '[' );
		size_t rb = line.rfind( ']' );
		if ( lb == std::string::npos || rb == std::string::npos || rb <= lb ) return vals;
		std::string inner = line.substr( lb + 1, rb - lb - 1 );
		for ( char& c : inner ) {
			if ( c == ',' ) c = ' ';
		}
		std::stringstream ss( inner );
		float v = 0.0f;
		while ( ss >> v ) {
			vals.push_back( v );
		}
		return vals;
	}

	float cachedMinAcc     = 98.0f;
	float cachedMinLoss    = 1e9f;
	size_t cachedMinParams = size_t( -1 );

	void refreshCutoffCache() {
		if ( entries.size() < 50 ) {
			cachedMinAcc	= 98.0f;
			cachedMinLoss	= 1e9f;
			cachedMinParams = size_t( -1 );
		} else {
			const auto& worst = entries.back();
			cachedMinAcc	  = worst.accuracy;
			cachedMinLoss	  = worst.loss;
			cachedMinParams	  = worst.paramCount;
		}
	}

	void sortEntries() {
		std::sort( entries.begin(), entries.end(), []( const savedModelEntry_t& a, const savedModelEntry_t& b ) {
			if ( a.accuracy != b.accuracy ) return ( a.accuracy > b.accuracy );
			if ( a.loss != b.loss ) return ( a.loss < b.loss );
			return ( a.paramCount < b.paramCount );
		} );
		if ( entries.size() > 50 ) entries.resize( 50 );
		refreshCutoffCache();
		if ( entries.empty() )
			selectedIdx = 0;
		else
			selectedIdx = std::clamp( selectedIdx, 0, int( entries.size() ) - 1 );
	}

	mutable std::mutex saveMtx;
	mutable std::jthread saveWorker;

	static void writeYamlSnapshot( std::vector< savedModelEntry_t > snapshot, std::filesystem::path path ) {
		std::string buf;
		buf.reserve( snapshot.size() * 65536 );
		buf += "# Violet MNIST Neural Network Leaderboard\nmodels:\n";
		char numBuf[ 64 ];
		for ( const auto& e : snapshot ) {
			buf += "  - name: \"" + e.name + "\"\n";
			buf += "    timestamp: \"" + e.timestamp + "\"\n";
			buf += fmt::format( "    accuracy: {:.4f}\n    loss: {:.6f}\n", e.accuracy, e.loss );
			buf += fmt::format( "    correct: {}\n    total: {}\n    epoch: {}\n    params: {}\n", e.correct, e.total, e.epoch,
					    e.paramCount );
			buf += fmt::format( "    lr: {:.6f}\n    momentum: {:.6f}\n    weightDecay: {:.6f}\n    activation: {}\n", e.learningRate,
					    e.momentum, e.weightDecay, int( e.activation ) );
			buf += "    topology: [";
			for ( size_t i = 0; i < e.topology.size(); ++i ) {
				if ( i > 0 ) buf += ", ";
				buf += std::to_string( e.topology[ i ] );
			}
			buf += "]\n    layers:\n";
			for ( size_t l = 0; l < e.layerWeights.size(); ++l ) {
				buf += "      - weights: [";
				for ( size_t i = 0; i < e.layerWeights[ l ].size(); ++i ) {
					if ( i > 0 ) buf += ", ";
					auto res = std::to_chars( numBuf, numBuf + sizeof( numBuf ), e.layerWeights[ l ][ i ] );
					buf.append( numBuf, res.ptr );
				}
				buf += "]\n        biases: [";
				for ( size_t i = 0; i < e.layerBiases[ l ].size(); ++i ) {
					if ( i > 0 ) buf += ", ";
					auto res = std::to_chars( numBuf, numBuf + sizeof( numBuf ), e.layerBiases[ l ][ i ] );
					buf.append( numBuf, res.ptr );
				}
				buf += "]\n";
			}
		}
		std::ofstream out( path, std::ios::binary );
		if ( out.is_open() ) out.write( buf.data(), std::streamsize( buf.size() ) );
	}

	bool saveToYaml( const std::filesystem::path& path ) const {
		std::lock_guard lk( saveMtx );
		if ( saveWorker.joinable() ) saveWorker.join();
		saveWorker = std::jthread( &mnistLeaderboard_t::writeYamlSnapshot, entries, path );
		return true;
	}

	bool loadFromYaml( const std::filesystem::path& path ) {
		std::ifstream in( path );
		if ( !in.is_open() ) return false;
		entries.clear();
		savedModelEntry_t cur{};
		bool inModel = false;
		std::string line;
		auto trimStr = []( std::string s ) {
			size_t a = s.find_first_not_of( " \t\r\n\"" );
			size_t b = s.find_last_not_of( " \t\r\n\"" );
			return ( a == std::string::npos ) ? std::string() : s.substr( a, b - a + 1 );
		};
		auto finalizeModel = [ & ]() {
			if ( cur.paramCount == 0 ) {
				for ( size_t i = 0; i + 1 < cur.topology.size(); ++i )
					cur.paramCount += size_t( cur.topology[ i ] ) * cur.topology[ i + 1 ] + cur.topology[ i + 1 ];
			}
			entries.push_back( std::move( cur ) );
		};
		while ( std::getline( in, line ) ) {
			size_t ind = line.find_first_not_of( " \t\r\n" );
			if ( ind == std::string::npos || line[ ind ] == '#' ) continue;
			std::string s = line.substr( ind );
			if ( s.rfind( "- name:", 0 ) == 0 ) {
				if ( inModel && !cur.topology.empty() ) finalizeModel();
				cur	 = {};
				inModel	 = true;
				cur.name = trimStr( s.substr( 7 ) );
			} else if ( !inModel ) {
				continue;
			} else if ( s.rfind( "timestamp:", 0 ) == 0 ) {
				cur.timestamp = trimStr( s.substr( 10 ) );
			} else if ( s.rfind( "accuracy:", 0 ) == 0 ) {
				cur.accuracy = std::stof( trimStr( s.substr( 9 ) ) );
			} else if ( s.rfind( "loss:", 0 ) == 0 ) {
				cur.loss = std::stof( trimStr( s.substr( 5 ) ) );
			} else if ( s.rfind( "correct:", 0 ) == 0 ) {
				cur.correct = uint32_t( std::stoul( trimStr( s.substr( 8 ) ) ) );
			} else if ( s.rfind( "total:", 0 ) == 0 ) {
				cur.total = uint32_t( std::stoul( trimStr( s.substr( 6 ) ) ) );
			} else if ( s.rfind( "epoch:", 0 ) == 0 ) {
				cur.epoch = uint32_t( std::stoul( trimStr( s.substr( 6 ) ) ) );
			} else if ( s.rfind( "params:", 0 ) == 0 ) {
				cur.paramCount = size_t( std::stoull( trimStr( s.substr( 7 ) ) ) );
			} else if ( s.rfind( "lr:", 0 ) == 0 ) {
				cur.learningRate = std::stof( trimStr( s.substr( 3 ) ) );
			} else if ( s.rfind( "momentum:", 0 ) == 0 ) {
				cur.momentum = std::stof( trimStr( s.substr( 9 ) ) );
			} else if ( s.rfind( "dropout:", 0 ) == 0 ) {
				cur.dropoutRate = std::stof( trimStr( s.substr( 8 ) ) );
			} else if ( s.rfind( "weightDecay:", 0 ) == 0 ) {
				cur.weightDecay = std::stof( trimStr( s.substr( 12 ) ) );
			} else if ( s.rfind( "optimizer:", 0 ) == 0 ) {
				cur.optimizer = optimizerType_e( std::stoi( trimStr( s.substr( 10 ) ) ) );
			} else if ( s.rfind( "activation:", 0 ) == 0 ) {
				cur.activation = activationType_e( std::stoi( trimStr( s.substr( 11 ) ) ) );
			} else if ( s.rfind( "topology:", 0 ) == 0 ) {
				cur.topology = cpuNeuralNet_t::parseTopology( s.substr( 9 ) );
			} else if ( s.rfind( "- weights:", 0 ) == 0 ) {
				cur.layerWeights.push_back( parseFloatArray( s ) );
			} else if ( s.rfind( "biases:", 0 ) == 0 ) {
				cur.layerBiases.push_back( parseFloatArray( s ) );
			}
		}
		if ( inModel && !cur.topology.empty() ) finalizeModel();
		sortEntries();
		return true;
	}

	bool qualifiesForLeaderboard( float accuracy, float lossVal, size_t paramCount ) const {
		if ( entries.size() < 50 ) return ( accuracy >= 98.0f );
		if ( accuracy != cachedMinAcc ) return ( accuracy > cachedMinAcc );
		if ( lossVal != cachedMinLoss ) return ( lossVal < cachedMinLoss );
		return ( paramCount <= cachedMinParams );
	}

	bool recordModel( const cpuNeuralNet_t& net, const std::string& runTimestamp, float accuracy, float lossVal, uint32_t correct, uint32_t total,
			  uint32_t epoch, const std::filesystem::path& yamlPath, bool allowDuplicate = false ) {
		size_t pCount = 0;
		for ( const auto& layer : net.layers )
			pCount += layer.weights.size() + layer.biases.size();

		if ( !qualifiesForLeaderboard( accuracy, lossVal, pCount ) ) return false;

		savedModelEntry_t e{};
		e.timestamp    = runTimestamp;
		e.accuracy     = accuracy;
		e.loss	       = lossVal;
		e.correct      = correct;
		e.total	       = total;
		e.epoch	       = epoch;
		e.learningRate = net.learningRate;
		e.momentum     = net.momentum;
		e.weightDecay  = net.weightDecay;
		e.dropoutRate  = net.dropoutRate;
		e.activation   = net.hiddenAct;
		e.optimizer    = net.optimizer;
		e.topology     = net.topology;
		e.name	       = fmt::format( "{:.2f}% | {} [Ep{}]", accuracy, activationName( net.hiddenAct ), epoch );
		e.paramCount   = pCount;
		e.layerWeights.resize( net.layers.size() );
		e.layerBiases.resize( net.layers.size() );
		for ( size_t l = 0; l < net.layers.size(); ++l ) {
			e.layerWeights[ l ] = net.layers[ l ].weights;
			e.layerBiases[ l ]  = net.layers[ l ].biases;
		}
		bool replaced = false;
		if ( !allowDuplicate ) {
			for ( auto& existing : entries ) {
				if ( !runTimestamp.empty() && existing.timestamp == runTimestamp ) {
					if ( e.accuracy > existing.accuracy || ( e.accuracy == existing.accuracy && e.loss < existing.loss ) ) {
						existing = std::move( e );
					}
					replaced = true;
					break;
				}
			}
		}
		if ( !replaced ) entries.push_back( std::move( e ) );
		sortEntries();
		saveToYaml( yamlPath );
		return true;
	}

	bool applyEntryToNet( int idx, cpuNeuralNet_t& net ) const {
		if ( idx < 0 || idx >= int( entries.size() ) ) return ( false );
		const auto& e = entries[ size_t( idx ) ];
		if ( e.topology.size() < 2 || e.layerWeights.size() != e.topology.size() - 1 ) return ( false );

		for ( size_t l = 0; l + 1 < e.topology.size(); ++l ) {
			size_t expectedW = size_t( e.topology[ l ] ) * size_t( e.topology[ l + 1 ] );
			size_t expectedB = size_t( e.topology[ l + 1 ] );
			if ( e.layerWeights[ l ].size() != expectedW ) return ( false );
			if ( l >= e.layerBiases.size() || e.layerBiases[ l ].size() != expectedB ) return ( false );
		}

		net.hiddenAct	 = e.activation;
		net.optimizer	 = e.optimizer;
		net.learningRate = e.learningRate;
		net.momentum	 = e.momentum;
		net.weightDecay	 = e.weightDecay;
		net.dropoutRate	 = e.dropoutRate;
		net.init( e.topology );
		for ( size_t l = 0; l < net.layers.size(); ++l ) {
			net.layers[ l ].weights = e.layerWeights[ l ];
			net.layers[ l ].biases	= e.layerBiases[ l ];
		}
		return ( true );
	}
};

#endif
