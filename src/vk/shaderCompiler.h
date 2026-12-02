// =============================================================================
// shaderCompiler.h - In-Process GLSL-to-SPIR-V Compiler (via glslang)
//   - Compiles .comp, .vert, and .frag shaders directly into memory (no temp files)
//   - Custom file includer supporting local relative and root shader includes
//   - Non-fatal error reporting so hot-reload preserves the last working shader
//   - Extensible entry point ready for future Slang integration
// =============================================================================
#ifndef SHADERCOMPILER_H
#define SHADERCOMPILER_H

#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>
#include <SPIRV/GlslangToSpv.h>
#include <fmt/core.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct shaderIncluder_t : public glslang::TShader::Includer {
	std::filesystem::path baseDir;
	explicit shaderIncluder_t( std::filesystem::path dir ) : baseDir( std::move( dir ) ) {}

	IncludeResult* includeLocal( const char* headerName, const char* includerName, size_t ) override {
		namespace fs = std::filesystem;
		fs::path candidate = baseDir / headerName;
		if ( !fs::exists( candidate ) ) candidate = fs::path( "shaders" ) / headerName;

		std::ifstream file( candidate, std::ios::binary );
		if ( !file.is_open() ) return ( nullptr );

		std::stringstream ss;
		ss << file.rdbuf();
		std::string content = ss.str();

		char* buf = new char[ content.size() ];
		std::memcpy( buf, content.data(), content.size() );
		return ( new IncludeResult( candidate.string(), buf, content.size(), buf ) );
	}

	void releaseInclude( IncludeResult* result ) override {
		if ( result ) {
			delete[] static_cast< char* >( result->userData );
			delete result;
		}
	}
};

struct shaderCompiler_t {
	shaderCompiler_t()  { glslang::InitializeProcess(); }
	~shaderCompiler_t() { glslang::FinalizeProcess(); }

	static EShLanguage inferStage( const std::filesystem::path& path ) {
		const std::string ext = path.extension().string();
		if ( ext == ".vert" ) return ( EShLangVertex );
		if ( ext == ".frag" ) return ( EShLangFragment );
		return ( EShLangCompute );
	}

	std::vector< uint32_t > compileToSpirv( const std::filesystem::path& path, EShLanguage stage ) const {
		std::ifstream file( path );
		if ( !file.is_open() ) {
			fmt::print( stderr, "[ShaderCompiler] File not found: {}\n", path.string() );
			return {};
		}

		std::stringstream ss;
		ss << file.rdbuf();
		std::string source = ss.str();
		const char* srcPtr = source.c_str();

		glslang::TShader shader( stage );
		shader.setStrings( &srcPtr, 1 );
		shader.setEnvInput( glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 130 );
		shader.setEnvClient( glslang::EShClientVulkan, glslang::EShTargetVulkan_1_3 );
		shader.setEnvTarget( glslang::EShTargetSpv, glslang::EShTargetSpv_1_6 );

		shaderIncluder_t includer( path.parent_path() );
		const EShMessages msgs = EShMessages( EShMsgSpvRules | EShMsgVulkanRules );
		if ( !shader.parse( GetDefaultResources(), 450, false, msgs, includer ) ) {
			fmt::print( stderr, "[ShaderCompiler] Compile error in {}:\n{}\n", path.string(), shader.getInfoLog() );
			return {};
		}

		glslang::TProgram program;
		program.addShader( &shader );
		if ( !program.link( msgs ) ) {
			fmt::print( stderr, "[ShaderCompiler] Link error in {}:\n{}\n", path.string(), program.getInfoLog() );
			return {};
		}

		std::vector< uint32_t > spirv;
		glslang::GlslangToSpv( *program.getIntermediate( stage ), spirv );
		return ( spirv );
	}
};

#endif
