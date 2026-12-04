#ifndef SHADERCOMPILER_H
#define SHADERCOMPILER_H

#include "../consoleUI.h"
#include <SPIRV/GlslangToSpv.h>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

struct shaderCompiler_t {
	shaderCompiler_t() { glslang::InitializeProcess(); }
	~shaderCompiler_t() { glslang::FinalizeProcess(); }

	static EShLanguage inferStage( const std::filesystem::path& path ) {
		const std::string ext = path.extension().string();
		if ( ext == ".vert" ) return ( EShLangVertex );
		if ( ext == ".frag" ) return ( EShLangFragment );
		return ( EShLangCompute );
	}

	static std::string preprocessIncludes( const std::filesystem::path& filePath, std::unordered_set< std::string >& visited, int depth = 0 ) {
		namespace fs = std::filesystem;
		if ( depth > 16 ) return {};
		std::error_code ec;
		fs::path canon	= fs::weakly_canonical( filePath, ec );
		std::string key = ec ? filePath.string() : canon.string();
		if ( visited.count( key ) ) return {};
		visited.insert( key );

		std::ifstream file( filePath, std::ios::binary );
		if ( !file.is_open() ) return {};

		const std::vector< fs::path > searchDirs = { filePath.parent_path(), fs::path( PROJECT_ROOT_DIR ) / "shaders",
							     fs::path( PROJECT_ROOT_DIR ) / "shaders" / "include",
							     fs::path( PROJECT_ROOT_DIR ) / "src" / "vk" };

		std::stringstream out;
		std::string line;
		bool firstLine = true;
		while ( std::getline( file, line ) ) {
			if ( firstLine ) {
				firstLine = false;
				if ( line.size() >= 3 && ( unsigned char )line[ 0 ] == 0xEF && ( unsigned char )line[ 1 ] == 0xBB &&
				     ( unsigned char )line[ 2 ] == 0xBF ) {
					line.erase( 0, 3 );
				}
			}
			if ( !line.empty() && line.back() == '\r' ) line.pop_back();
			const size_t pos = line.find( "#include" );
			if ( pos != std::string::npos ) {
				const size_t q1 = line.find( '"', pos + 8 );
				const size_t q2 = ( q1 != std::string::npos ) ? line.find( '"', q1 + 1 ) : std::string::npos;
				if ( q1 != std::string::npos && q2 != std::string::npos ) {
					const std::string incName = line.substr( q1 + 1, q2 - q1 - 1 );
					for ( const auto& dir : searchDirs ) {
						fs::path cand = dir / incName;
						if ( fs::exists( cand, ec ) ) {
							out << preprocessIncludes( cand, visited, depth + 1 ) << '\n';
							break;
						}
					}
					continue;
				}
			}
			out << line << '\n';
		}
		return ( out.str() );
	}

	std::vector< uint32_t > compileToSpirv( const std::filesystem::path& path, EShLanguage stage ) const {
		PROFILE_SCOPE( path.filename().string() );
		static const bool ready = glslang::InitializeProcess();
		( void )ready;

		std::unordered_set< std::string > visited;
		std::string source;
		{
			PROFILE_SCOPE( "preprocessIncludes" );
			source = preprocessIncludes( path, visited );
		}
		if ( source.empty() ) return {};

		const char* srcPtr = source.c_str();
		glslang::TShader shader( stage );
		shader.setStrings( &srcPtr, 1 );
		shader.setEnvInput( glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 100 );
		shader.setEnvClient( glslang::EShClientVulkan, glslang::EShTargetVulkan_1_3 );
		shader.setEnvTarget( glslang::EShTargetSpv, glslang::EShTargetSpv_1_6 );

		const EShMessages msgs	    = EShMessages( EShMsgSpvRules | EShMsgVulkanRules );
		const TBuiltInResource* res = GetDefaultResources() ? GetDefaultResources() : GetResources();
		{
			PROFILE_SCOPE( "glslang::parse" );
			if ( !shader.parse( res, 450, false, msgs ) ) {
				fmt::print( stderr, "[ShaderCompiler] Compile error in {}:\n{}\n", path.string(), shader.getInfoLog() );
				return {};
			}
		}

		glslang::TProgram program;
		program.addShader( &shader );
		{
			PROFILE_SCOPE( "glslang::link" );
			if ( !program.link( msgs ) ) {
				fmt::print( stderr, "[ShaderCompiler] Link error in {}:\n{}\n", path.string(), program.getInfoLog() );
				return {};
			}
		}

		std::vector< uint32_t > spirv;
		{
			PROFILE_SCOPE( "GlslangToSpv" );
			glslang::GlslangToSpv( *program.getIntermediate( stage ), spirv );
		}
		return ( spirv );
	}
};

#endif
