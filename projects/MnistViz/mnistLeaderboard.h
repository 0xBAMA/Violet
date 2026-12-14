// =============================================================================
// mnistLeaderboard.h - YAML Network & Hyperparameter Leaderboard
// =============================================================================
#ifndef MNISTLEADERBOARD_H
#define MNISTLEADERBOARD_H

#include "cpuNeuralNet.h"
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct savedModelEntry_t {
	std::string name;
	std::string timestamp;
	float accuracy		    = 0.0f;
	uint32_t correct	    = 0;
	uint32_t total		    = 0;
	uint32_t epoch		    = 0;
	size_t paramCount	    = 0;
	float learningRate	    = 0.015f;
	float momentum		    = 0.90f;
	float weightDecay	    = 0.0001f;
	activationType_e activation = activationType_e::RELU;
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

	void sortEntries() {
		std::sort( entries.begin(), entries.end(), []( const savedModelEntry_t& a, const savedModelEntry_t& b ) {
			return ( a.accuracy != b.accuracy ) ? ( a.accuracy > b.accuracy ) : ( a.correct > b.correct );
		} );
		if ( entries.size() > 50 ) entries.resize( 50 );
		if ( entries.empty() )
			selectedIdx = 0;
		else
			selectedIdx = std::clamp( selectedIdx, 0, int( entries.size() ) - 1 );
	}

	bool saveToYaml( const std::filesystem::path& path ) const {
		std::ofstream out( path, std::ios::binary );
		if ( !out.is_open() ) return false;
		out << "# Violet MNIST Neural Network Leaderboard\nmodels:\n";
		for ( const auto& e : entries ) {
			out << "  - name: \"" << e.name << "\"\n";
			out << "    timestamp: \"" << e.timestamp << "\"\n";
			out << fmt::format( "    accuracy: {:.4f}\n", e.accuracy );
			out << "    correct: " << e.correct << "\n";
			out << "    total: " << e.total << "\n";
			out << "    epoch: " << e.epoch << "\n";
			out << "    params: " << e.paramCount << "\n";
			out << fmt::format( "    lr: {:.6f}\n", e.learningRate );
			out << fmt::format( "    momentum: {:.6f}\n", e.momentum );
			out << fmt::format( "    weightDecay: {:.6f}\n", e.weightDecay );
			out << "    activation: " << int( e.activation ) << "\n";
			out << "    topology: [";
			for ( size_t i = 0; i < e.topology.size(); ++i ) {
				if ( i > 0 ) out << ", ";
				out << e.topology[ i ];
			}
			out << "]\n    layers:\n";
			for ( size_t l = 0; l < e.layerWeights.size(); ++l ) {
				out << "      - weights: [";
				for ( size_t i = 0; i < e.layerWeights[ l ].size(); ++i ) {
					if ( i > 0 ) out << ", ";
					out << e.layerWeights[ l ][ i ];
				}
				out << "]\n        biases: [";
				for ( size_t i = 0; i < e.layerBiases[ l ].size(); ++i ) {
					if ( i > 0 ) out << ", ";
					out << e.layerBiases[ l ][ i ];
				}
				out << "]\n";
			}
		}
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
			} else if ( s.rfind( "weightDecay:", 0 ) == 0 ) {
				cur.weightDecay = std::stof( trimStr( s.substr( 12 ) ) );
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

	void recordModel( const cpuNeuralNet_t& net, const std::string& runTimestamp, float accuracy, uint32_t correct, uint32_t total,
			  uint32_t epoch, const std::filesystem::path& yamlPath ) {
		savedModelEntry_t e{};
		e.timestamp    = runTimestamp;
		e.accuracy     = accuracy;
		e.correct      = correct;
		e.total	       = total;
		e.epoch	       = epoch;
		e.learningRate = net.learningRate;
		e.momentum     = net.momentum;
		e.weightDecay  = net.weightDecay;
		e.activation   = net.hiddenAct;
		e.topology     = net.topology;
		e.name	       = fmt::format( "{:.2f}% | {} [Ep{}]", accuracy, activationName( net.hiddenAct ), epoch );
		e.paramCount   = 0;
		e.layerWeights.resize( net.layers.size() );
		e.layerBiases.resize( net.layers.size() );
		for ( size_t l = 0; l < net.layers.size(); ++l ) {
			e.paramCount += net.layers[ l ].weights.size() + net.layers[ l ].biases.size();
			e.layerWeights[ l ] = net.layers[ l ].weights;
			e.layerBiases[ l ]  = net.layers[ l ].biases;
		}
		bool replaced = false;
		for ( auto& existing : entries ) {
			if ( !runTimestamp.empty() && existing.timestamp == runTimestamp ) {
				existing = std::move( e );
				replaced = true;
				break;
			}
		}
		if ( !replaced ) entries.push_back( std::move( e ) );
		sortEntries();
		saveToYaml( yamlPath );
	}

	bool applyEntryToNet( int idx, cpuNeuralNet_t& net ) const {
		if ( idx < 0 || idx >= int( entries.size() ) ) return false;
		const auto& e = entries[ size_t( idx ) ];
		if ( e.topology.size() < 2 || e.layerWeights.size() != e.topology.size() - 1 ) return false;
		net.hiddenAct	 = e.activation;
		net.learningRate = e.learningRate;
		net.momentum	 = e.momentum;
		net.weightDecay	 = e.weightDecay;
		net.init( e.topology );
		for ( size_t l = 0; l < net.layers.size(); ++l ) {
			if ( e.layerWeights[ l ].size() == net.layers[ l ].weights.size() ) net.layers[ l ].weights = e.layerWeights[ l ];
			if ( l < e.layerBiases.size() && e.layerBiases[ l ].size() == net.layers[ l ].biases.size() )
				net.layers[ l ].biases = e.layerBiases[ l ];
		}
		return true;
	}
};

#endif
