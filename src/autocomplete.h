#ifndef AUTOCOMPLETE_H
#define AUTOCOMPLETE_H

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct autocompleteTrie_t {
	struct node_t {
		std::array< std::unique_ptr< node_t >, 128 > next{};
		bool isKey	  = false;
		unsigned int freq = 0;
		std::string word;
	};

	std::unique_ptr< node_t > root = std::make_unique< node_t >();

	bool insert( std::string_view word, unsigned int freq = 100 ) {
		if ( word.empty() ) return ( false );
		node_t* cur = root.get();
		for ( unsigned char c : word ) {
			if ( c >= 128 ) return ( false );
			if ( !cur->next[ c ] ) cur->next[ c ] = std::make_unique< node_t >();
			cur = cur->next[ c ].get();
		}
		if ( cur->isKey ) return ( false );
		cur->isKey = true;
		cur->freq  = freq;
		cur->word  = std::string( word );
		return ( true );
	}

	bool find( std::string_view word ) const {
		const node_t* cur = root.get();
		for ( unsigned char c : word ) {
			if ( c >= 128 || !cur->next[ c ] ) return ( false );
			cur = cur->next[ c ].get();
		}
		return ( cur->isKey );
	}

	std::vector< std::string > predictCompletions( std::string_view prefix, unsigned int maxCount = 16 ) const {
		std::vector< std::string > out;
		if ( prefix.empty() || maxCount == 0 ) return ( out );
		const node_t* cur = root.get();
		for ( unsigned char c : prefix ) {
			if ( c >= 128 || !cur->next[ c ] ) return ( out );
			cur = cur->next[ c ].get();
		}
		std::vector< const node_t* > matches;
		collect( cur, matches );
		std::sort( matches.begin(), matches.end(),
			   []( const node_t* a, const node_t* b ) { return ( a->freq != b->freq ? a->freq > b->freq : a->word < b->word ); } );
		for ( size_t i = 0; i < matches.size() && out.size() < maxCount; ++i )
			out.push_back( matches[ i ]->word );
		return ( out );
	}

private:
	static void collect( const node_t* n, std::vector< const node_t* >& out ) {
		if ( !n ) return;
		if ( n->isKey ) out.push_back( n );
		for ( const auto& child : n->next )
			if ( child ) collect( child.get(), out );
	}
};

#endif
