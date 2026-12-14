#ifndef PROJECTREGISTRY_H
#define PROJECTREGISTRY_H

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct engineBase_t;

enum class projectKind_e { DEMO, PROJECT };

struct projectEntry_t {
	projectKind_e kind = projectKind_e::PROJECT;
	std::string name;
	std::string description;
	std::string thumbnailPath;
	std::vector< std::string > sourceFiles;
	std::function< std::unique_ptr< engineBase_t >() > createFn;
};

struct projectRegistry_t {
	std::vector< projectEntry_t > entries;
	std::string nextProjectName;
	bool switchRequested = false;

	static projectRegistry_t& instance() {
		static projectRegistry_t registry;
		return ( registry );
	}

	void registerEntry( projectKind_e entryKind, std::string entryName, std::string entryDesc, std::string thumbPath,
			    std::vector< std::string > files, std::function< std::unique_ptr< engineBase_t >() > factory ) {
		entries.push_back(
		    { entryKind, std::move( entryName ), std::move( entryDesc ), std::move( thumbPath ), std::move( files ), std::move( factory ) } );
		std::sort( entries.begin(), entries.end(),
			   []( const projectEntry_t& left, const projectEntry_t& right ) { return ( left.name < right.name ); } );
	}

	const projectEntry_t* findEntry( const std::string& entryName ) const {
		for ( const auto& entry : entries ) {
			if ( entry.name == entryName ) return ( &entry );
		}
		return ( nullptr );
	}

	void requestSwitch( const std::string& entryName ) {
		nextProjectName = entryName;
		switchRequested = true;
	}
};

struct projectRegistrar_t {
	projectRegistrar_t( projectKind_e entryKind, const char* entryName, const char* entryDesc, const char* thumbPath,
			    std::vector< std::string > files, std::function< std::unique_ptr< engineBase_t >() > factory ) {
		projectRegistry_t::instance().registerEntry( entryKind, entryName, entryDesc, thumbPath ? thumbPath : "", std::move( files ),
							     std::move( factory ) );
	}
};

#define VIOLET_REGISTER_DEMO( nameStr, descStr, thumbStr, appType, ... )                                                                             \
	static projectRegistrar_t _violetDemoReg_##appType( projectKind_e::DEMO, nameStr, descStr, thumbStr, { __VA_ARGS__ },                        \
							    []() -> std::unique_ptr< engineBase_t > { return std::make_unique< appType >(); } )

#define VIOLET_REGISTER_PROJECT( nameStr, descStr, thumbStr, appType, ... )                                                                          \
	static projectRegistrar_t _violetProjReg_##appType( projectKind_e::PROJECT, nameStr, descStr, thumbStr, { __VA_ARGS__ },                     \
							    []() -> std::unique_ptr< engineBase_t > { return std::make_unique< appType >(); } )

#endif
