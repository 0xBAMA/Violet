// =============================================================================
// draftingMode.h - Win98 Lens Prescription Editor & Reference Image Calibrator
// =============================================================================
#ifndef DRAFTINGMODE_H
#define DRAFTINGMODE_H

#include "consoleUI.h"
#include "inputHandler.h"
#include "lens.h"
#include "lensUiHelpers.h"
#include "terminal.h"
#include "util/systemCompat.h"
#include "vk/pipelineManager.h"
#include "vk/textureManager.h"
#include "win98Gui.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fmt/format.h>
#include <string>
#include <vector>

// clang-format off
enum class refTool_e { PAN = 0, PICK_ZERO, PICK_SCALE_A, PICK_SCALE_B, PICK_ARC_VERTEX, PICK_ARC_RIM, PICK_THICK_A, PICK_THICK_B };
// clang-format on

struct alignas( 16 ) refPreviewUbo_t {
	glm::vec4 panZoomAngle{ 0.0f, 0.0f, 1.0f, 0.0f };
	glm::uvec4 texInfo{ bindless::INVALID_HANDLE, 0u, 1280u, 720u };
	glm::vec4 zeroMarker{ 0.0f, 0.0f, 0.0f, 0.0f };
	glm::vec4 scaleMarkers{ 0.0f, 0.0f, 0.0f, 0.0f };
	glm::vec4 lensOverlay{ 0.0f, 0.0f, -1.0f, 0.0f };
	glm::vec4 filmMeta{ 0.0f, 20.0f, 12.0f, 0.0f };
	gpuInterfaceDescription_t interfaces[ MAX_LENS_INTERFACES ]{};
};

struct draftingMode_t {
	static constexpr std::array< float, 6 > ROT_STEPS = { 90.0f, 5.0f, 1.0f, -1.0f, -5.0f, -90.0f };
	static constexpr std::array< const char*, 6 > ROT_LABELS = { "+90", "+5", "+1", "-1", "-5", "-90" };

	bool active = false;
	int selectedRow = -1;
	lensRowEditor_t* rowEditor = nullptr;
	int lastClickedTableRow = -1;
	uint64_t lastTableClickMs = 0;
	int selectedFileIdx = -1;
	int lastClickedFileIdx = -1;
	uint64_t lastFileClickMs = 0;
	int selectedYamlIdx = -1;
	int lastClickedYamlIdx = -1;
	uint64_t lastYamlClickMs = 0;

	lens_t* lens = nullptr;
	win98Manager_t* gui = nullptr;
	vulkanContext_t* vkCtx = nullptr;
	textureManager_t* texMgr = nullptr;

	glm::ivec4 yamlListBox{ 0, 0, 0, 0 };
	glm::ivec4 yamlLoadBtnRect{ 0, 0, 0, 0 };
	glm::ivec4 yamlRefreshBtnRect{ 0, 0, 0, 0 };
	glm::ivec4 tableBox{ 0, 0, 0, 0 };
	glm::ivec4 fileListBox{ 0, 0, 0, 0 };
	glm::ivec4 loadBtnRect{ 0, 0, 0, 0 };
	glm::ivec4 clearBtnRect{ 0, 0, 0, 0 };
	std::array< glm::ivec4, 6 > rotBtnRects{};
	std::vector< std::filesystem::path > designFiles;
	std::vector< std::filesystem::path > prescriptionFiles;
	float autoFitMmPerUnit = 0.0f;

	uint32_t refTexId = bindless::INVALID_HANDLE;
	glm::vec2 panOffset = glm::vec2( 0.0f );
	float zoomLevel = 1.0f;
	float rotationDeg = 0.0f;
	bool panningCanvas = false;
	allocatedBuffer_t refUbo{};

	refTool_e activeTool = refTool_e::PAN;
	bool hasZero = false;
	glm::vec2 zeroImgPos = glm::vec2( 0.0f );
	bool hasScaleA = false;
	bool hasScaleB = false;
	glm::vec2 scalePtA = glm::vec2( 0.0f );
	glm::vec2 scalePtB = glm::vec2( 0.0f );
	float scaleUnitsVal = 100.0f;
	bool hasArcPtA = false;
	bool hasArcPtB = false;
	glm::vec2 arcPtA = glm::vec2( 0.0f );
	glm::vec2 arcPtB = glm::vec2( 0.0f );
	bool hasThickPtA = false;
	bool hasThickPtB = false;
	glm::vec2 thickPtA = glm::vec2( 0.0f );
	glm::vec2 thickPtB = glm::vec2( 0.0f );

	static std::string fmtSigned5( float val, bool allowInf = false ) {
		if ( allowInf && std::abs( val ) >= LENS_INF * 0.5f ) return "        INF";
		const char sign = ( val < 0.0f ) ? '-' : ' ';
		return fmt::format( "{}{:10.5f}", sign, std::abs( val ) );
	}

	static bool parseFloat( const std::string& raw, float& outVal, bool allowInf = false ) {
		std::string s;
		for ( unsigned char ch : raw )
			if ( !std::isspace( ch ) ) s.push_back( char( std::tolower( ch ) ) );
		if ( s.empty() ) return false;
		if ( allowInf && ( s == "inf" || s == "+inf" ) ) {
			outVal = LENS_INF;
			return true;
		}
		if ( allowInf && s == "-inf" ) {
			outVal = -LENS_INF;
			return true;
		}
		char* endPtr = nullptr;
		const float v = std::strtof( s.c_str(), &endPtr );
		if ( endPtr == s.c_str() || *endPtr != '\0' || !std::isfinite( v ) ) return false;
		outVal = v;
		return true;
	}

	static bool isSupportedImage( const std::filesystem::path& p ) {
		std::string ext = p.extension().string();
		for ( char& c : ext )
			c = char( std::tolower( static_cast< unsigned char >( c ) ) );
		return ( ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" || ext == ".hdr" || ext == ".exr" );
	}

	glm::vec2 screenToView( ivec2 mp, VkExtent2D extent ) const {
		const float w = float( std::max( 1u, extent.width ) );
		const float h = float( std::max( 1u, extent.height ) );
		const float ar = w / h;
		return { ( float( mp.x ) / w - 0.5f ) * ar, float( mp.y ) / h - 0.5f };
	}

	glm::vec2 screenToImagePlane( ivec2 mp, VkExtent2D extent ) const {
		glm::vec2 p = ( screenToView( mp, extent ) - panOffset ) / std::max( 0.05f, zoomLevel );
		const float rad = -glm::radians( rotationDeg );
		const float c = std::cos( rad );
		const float s = std::sin( rad );
		return { p.x * c - p.y * s, p.x * s + p.y * c };
	}

	float unitsPerImageUnit() const {
		if ( hasScaleA && hasScaleB ) {
			const float d = glm::length( scalePtB - scalePtA );
			if ( d > 1e-6f ) return scaleUnitsVal / d;
		}
		return autoFitMmPerUnit;
	}

	void refreshDesignFiles() {
		namespace fs = std::filesystem;
		designFiles.clear();
		const fs::path dir = fs::path( PROJECT_ROOT_DIR ) / "projects" / "LensUtil" / "designs";
		std::error_code ec;
		fs::create_directories( dir, ec );
		for ( const auto& entry : fs::directory_iterator( dir, ec ) ) {
			if ( entry.is_regular_file( ec ) && isSupportedImage( entry.path() ) ) designFiles.push_back( entry.path() );
		}
		std::sort( designFiles.begin(), designFiles.end() );
	}

	void loadDesignFile( int idx ) {
		if ( !texMgr || idx < 0 || idx >= int( designFiles.size() ) ) return;
		selectedFileIdx = idx;
		image4u_t img( designFiles[ idx ].generic_string() );
		if ( img.getWidth() > 0 && img.getHeight() > 0 ) {
			refTexId = texMgr->uploadRGBA8( "LensDesignRef", img, false );
			panOffset = glm::vec2( 0.0f );
			zoomLevel = 1.0f;
			rotationDeg = 0.0f;
			hasZero = false;
			hasScaleA = false;
			hasScaleB = false;
			activeTool = refTool_e::PAN;
		}
	}

	void refreshPrescriptionFiles() {
		namespace fs = std::filesystem;
		prescriptionFiles.clear();
		const fs::path dir = fs::path( PROJECT_ROOT_DIR ) / "projects" / "LensUtil" / "prescriptions";
		std::error_code ec;
		fs::create_directories( dir, ec );
		for ( const auto& entry : fs::directory_iterator( dir, ec ) ) {
			if ( !entry.is_regular_file( ec ) ) continue;
			std::string ext = entry.path().extension().string();
			for ( char& c : ext )
				c = char( std::tolower( static_cast< unsigned char >( c ) ) );
			if ( ext == ".yaml" || ext == ".yml" ) prescriptionFiles.push_back( entry.path() );
		}
		std::sort( prescriptionFiles.begin(), prescriptionFiles.end() );
	}

	void fitLensToViewport() {
		if ( !lens ) return;
		const gpuLensDescription_t packed = lens->packGpuDescription();
		float totalLen = 0.0f;
		for ( size_t i = 0; i < lens->interfaces.size(); ++i ) {
			if ( i + 1 < lens->interfaces.size() ) totalLen += std::max( 0.0f, lens->interfaces[ i ].thickness );
		}
		const float spanX = std::max( 10.0f, totalLen );
		const float spanY = std::max( 10.0f, packed.maxSemiAperture * 2.2f );

		panOffset = glm::vec2( 0.0f );
		zoomLevel = 1.0f;
		rotationDeg = 0.0f;
		hasScaleA = false;
		hasScaleB = false;
		hasZero = true;
		zeroImgPos = glm::vec2( -0.45f, 0.0f );
		autoFitMmPerUnit = std::max( spanX / 1.05f, spanY / 0.65f );
	}

	void loadPrescriptionFile( int idx ) {
		if ( !lens || idx < 0 || idx >= int( prescriptionFiles.size() ) ) return;
		selectedYamlIdx = idx;
		if ( lens->loadYaml( prescriptionFiles[ idx ] ) ) {
			selectedRow = -1;
			if ( gui ) {
				gui->setString( "lensTableWin", "inLensName", lens->name );
				gui->setString( "lensTableWin", "inLensSource", lens->source );
			}
			fitLensToViewport();
			VIOLET_LOG( "Loaded prescription -> {}", prescriptionFiles[ idx ].filename().string() );
		} else {
			VIOLET_ERR( "Failed to load prescription -> {}", prescriptionFiles[ idx ].generic_string() );
		}
	}

	void savePrescriptionYaml() {
		if ( !lens || !gui ) return;
		lens->name = gui->getString( "lensTableWin", "inLensName" );
		lens->source = gui->getString( "lensTableWin", "inLensSource" );

		const std::time_t now = std::time( nullptr );
		const std::tm ltm = agnosticLocaltime( now );
		const std::string fname = fmt::format( "lens_{:04d}{:02d}{:02d}_{:02d}{:02d}{:02d}.yaml", ltm.tm_year + 1900, ltm.tm_mon + 1, ltm.tm_mday, ltm.tm_hour, ltm.tm_min, ltm.tm_sec );
		const std::filesystem::path outPath = std::filesystem::path( PROJECT_ROOT_DIR ) / "projects" / "LensUtil" / "prescriptions" / fname;
		if ( lens->saveYaml( outPath ) ) {
			refreshPrescriptionFiles();
			VIOLET_LOG( "Saved prescription YAML -> projects/LensUtil/prescriptions/{}", fname );
		} else {
			VIOLET_ERR( "Failed to save prescription YAML -> {}", outPath.generic_string() );
		}
	}

	void init( vulkanContext_t& ctx, pipelineManager_t& pipelines, textureManager_t& textures, win98Manager_t& guiMgr, lens_t& targetLens ) {
		vkCtx = &ctx;
		texMgr = &textures;
		gui = &guiMgr;
		lens = &targetLens;

		refUbo = vkCtx->createBuffer( sizeof( refPreviewUbo_t ), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "LensRefPreviewUBO" );

		rasterConfig_t cfg{};
		cfg.name = "LensRefPreview";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/fullscreen.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/projects/LensUtil/shaders/refPreview.frag";
		cfg.drawImage = gui->drawImage;
		cfg.clearColor = true;
		cfg.depthTest = false;
		cfg.depthWrite = false;
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sizeof( refPreviewUbo_t ), 0, [ this ]() { return resource_t( refUbo.buffer ); } } };
		cfg.dispatch = []( VkCommandBuffer c ) { vkCmdDraw( c, 3, 1, 0, 0 ); };
		pipelines.add( cfg );

		auto addField = [ & ]( win98Window_t& win, const char* id, const char* lbl, const char* defVal ) {
			win98Element_t l{};
			l.id = id + std::string( "_lbl" );
			l.label = lbl;
			l.type = win98ElemType_e::LABEL;
			win.elements.push_back( l );

			win98Element_t inp{};
			inp.id = id;
			inp.type = win98ElemType_e::TEXT_INPUT;
			inp.sVal = defVal;
			win.elements.push_back( inp );
		};

		// Window 1: Resizable Lens Prescription Table + Name / Source / Save YAML
		win98Window_t tableWin{};
		tableWin.id = "lensTableWin";
		tableWin.title = "Lens Prescription Table";
		tableWin.x = 28;
		tableWin.y = 32;
		tableWin.w = 810;
		tableWin.h = 750;
		tableWin.minW = 740;
		tableWin.minH = 300;
		tableWin.visible = false;
		tableWin.closeable = false;
		tableWin.resizable = true;

		addField( tableWin, "inLensName", "Lens Name:", "" );
		addField( tableWin, "inLensSource", "Source / Patent Reference:", "" );

		win98Element_t saveBtn{};
		saveBtn.id = "btnSaveYaml";
		saveBtn.label = "Save YAML";
		saveBtn.type = win98ElemType_e::BUTTON;
		tableWin.elements.push_back( saveBtn );

		win98Element_t delBtn{};
		delBtn.id = "btnDeleteRow";
		delBtn.label = "Delete (Select Row Below)";
		delBtn.type = win98ElemType_e::BUTTON;
		tableWin.elements.push_back( delBtn );

		tableWin.customDraw = [ this ]( win98Manager_t& mgr, textLayer_t* lyr ) { drawPrescriptionTable( mgr, lyr ); };
		gui->addWindow( std::move( tableWin ) );

		gui->bindButton( "lensTableWin", "btnSaveYaml", [ this ]() { savePrescriptionYaml(); } );
		gui->bindButton( "lensTableWin", "btnDeleteRow", [ this ]() {
			if ( !lens || selectedRow < 0 || selectedRow >= int( lens->interfaces.size() ) ) return;
			lens->interfaces.erase( lens->interfaces.begin() + selectedRow );
			selectedRow = lens->interfaces.empty() ? -1 : std::min( selectedRow, int( lens->interfaces.size() ) - 1 );
		} );

		// Window 2: Add Interface Parameter Entry (with optional Glass Type)
		win98Window_t entryWin{};
		entryWin.id = "lensEntryWin";
		entryWin.title = "Add Lens Interface";
		entryWin.x = 854;
		entryWin.y = 32;
		entryWin.w = 290;
		entryWin.h = 490;
		entryWin.visible = false;
		entryWin.closeable = false;

		addField( entryWin, "inRadius", "Radius (mm, or inf):", "" );
		addField( entryWin, "inThick", "Thickness (mm):", "" );
		addField( entryWin, "inSemiAp", "Semi-Aperture (mm):", "" );
		addField( entryWin, "inIor", "IoR (nd, 1.0003 = Air):", "1.00030" );
		addField( entryWin, "inAbbe", "Abbe Number (Vd):", "89.30000" );
		addField( entryWin, "inGlass", "Glass Type (optional):", "" );

		win98Element_t addBtn{};
		addBtn.id = "btnAddInterface";
		addBtn.label = "Add";
		addBtn.type = win98ElemType_e::BUTTON;
		entryWin.elements.push_back( addBtn );
		win98Element_t arcBtn{};
		arcBtn.id = "btnPickArc";
		arcBtn.label = "Measure Arc (Axis + Rim Clicks)";
		arcBtn.type = win98ElemType_e::BUTTON;
		win98Element_t thickBtn{};
		thickBtn.id = "btnPickThick";
		thickBtn.label = "Measure Thickness (2 Axis Clicks)";
		thickBtn.type = win98ElemType_e::BUTTON;
		entryWin.elements.insert( entryWin.elements.begin(), thickBtn );
		entryWin.elements.insert( entryWin.elements.begin(), arcBtn );
		win98Element_t legBtn{};
		legBtn.id = "btnGlassLegend";
		legBtn.label = "Glass Color Legend";
		legBtn.type = win98ElemType_e::BUTTON;
		entryWin.elements.push_back( legBtn );
		gui->addWindow( std::move( entryWin ) );
		gui->bindButton( "lensEntryWin", "btnAddInterface", [ this ]() { appendFromInputs(); } );

		// Window 3: Taller Reference Design Image Loader, Calibration & Rotation
		win98Window_t refWin{};
		refWin.id = "lensRefWin";
		refWin.title = "Reference Design Image";
		refWin.x = 28;
		refWin.y = 800;
		refWin.w = 460;
		refWin.h = 700;
		refWin.minW = 420;
		refWin.minH = 420;
		refWin.visible = false;
		refWin.closeable = false;
		refWin.resizable = true;

		auto addRefBtn = [ & ]( const char* id, const char* lbl ) {
			win98Element_t b{};
			b.id = id;
			b.label = lbl;
			b.type = win98ElemType_e::BUTTON;
			refWin.elements.push_back( b );
		};

		addRefBtn( "btnRefreshFiles", "Refresh designs/ Folder" );
		addRefBtn( "btnResetRef", "Reset Pan / Zoom / Angle" );
		addField( refWin, "inScaleUnits", "Scale Units (mm):", "100.00000" );
		addRefBtn( "btnPickZero", "Set Zero Point on Drawing" );
		addRefBtn( "btnPickScale", "Set Scale Endpoints (2 Clicks)" );

		win98Element_t chkFilm{};
		chkFilm.id = "chkShowFilm";
		chkFilm.label = "Show Film Plane";
		chkFilm.type = win98ElemType_e::CHECKBOX;
		chkFilm.bVal = true;
		refWin.elements.push_back( chkFilm );

		refWin.customDraw = [ this ]( win98Manager_t& mgr, textLayer_t* lyr ) { drawRefWindowContents( mgr, lyr ); };
		gui->addWindow( std::move( refWin ) );

		gui->bindButton( "lensRefWin", "btnRefreshFiles", [ this ]() { refreshDesignFiles(); } );
		gui->bindButton( "lensRefWin", "btnResetRef", [ this ]() {
			panOffset = glm::vec2( 0.0f );
			zoomLevel = 1.0f;
			rotationDeg = 0.0f;
		} );
		gui->bindButton( "lensRefWin", "btnPickZero", [ this ]() { activeTool = ( activeTool == refTool_e::PICK_ZERO ) ? refTool_e::PAN : refTool_e::PICK_ZERO; } );
		gui->bindButton( "lensEntryWin", "btnPickThick", [ this ]() {
			if ( !hasZero ) {
				VIOLET_WARN( "Set Zero Point first to define the optical axis" );
				return;
			}
			if ( activeTool == refTool_e::PICK_THICK_A || activeTool == refTool_e::PICK_THICK_B ) {
				activeTool = refTool_e::PAN;
			} else {
				hasThickPtA = false;
				hasThickPtB = false;
				activeTool = refTool_e::PICK_THICK_A;
			}
		} );
		gui->bindButton( "lensEntryWin", "btnPickArc", [ this ]() {
			if ( !hasZero ) {
				VIOLET_WARN( "Set Zero Point first to define the optical axis" );
				return;
			}
			if ( activeTool == refTool_e::PICK_ARC_VERTEX || activeTool == refTool_e::PICK_ARC_RIM ) {
				activeTool = refTool_e::PAN;
			} else {
				hasArcPtA = false;
				hasArcPtB = false;
				activeTool = refTool_e::PICK_ARC_VERTEX;
			}
		} );
		gui->bindButton( "lensRefWin", "btnPickScale", [ this ]() {
			if ( true ) {
				if ( activeTool == refTool_e::PICK_SCALE_A || activeTool == refTool_e::PICK_SCALE_B ) {
					activeTool = refTool_e::PAN;
				} else {
					hasScaleA = false;
					hasScaleB = false;
					activeTool = refTool_e::PICK_SCALE_A;
				}
			}
		} );

		refreshDesignFiles();
		refreshPrescriptionFiles();
	}

	void deriveArcToInputs() {
		if ( !gui || !hasZero || !hasArcPtA || !hasArcPtB ) return;
		const float mmPerUnit = unitsPerImageUnit();
		const float scaleMm = ( mmPerUnit > 1e-6f ) ? mmPerUnit : ( 1.0f / 0.0045f );
		const float dz = ( arcPtB.x - arcPtA.x ) * scaleMm;
		const float semiAp = std::abs( arcPtB.y - zeroImgPos.y ) * scaleMm;
		if ( semiAp <= 1e-4f ) return;

		std::string radStr = "inf";
		if ( std::abs( dz ) > 1e-4f ) {
			const float rad = ( dz * dz + semiAp * semiAp ) / ( 2.0f * dz );
			if ( std::abs( rad ) < LENS_INF * 0.5f ) radStr = fmt::format( "{:.5f}", rad );
		}

		gui->setString( "lensEntryWin", "inRadius", radStr );
		gui->setString( "lensEntryWin", "inSemiAp", fmt::format( "{:.5f}", semiAp ) );
		gui->focusedInput = "inThick";
		VIOLET_LOG( "Estimated Arc -> R={} mm, Semi-Ap={:.3f} mm", radStr, semiAp );
	}

	void deriveThicknessToInput() {
		if ( !gui || !hasZero || !hasThickPtA || !hasThickPtB ) return;
		const float mmPerUnit = unitsPerImageUnit();
		const float scaleMm = ( mmPerUnit > 1e-6f ) ? mmPerUnit : ( 1.0f / 0.0045f );
		const float thickMm = std::abs( thickPtB.x - thickPtA.x ) * scaleMm;
		gui->setString( "lensEntryWin", "inThick", fmt::format( "{:.5f}", thickMm ) );
		gui->focusedInput = "inSemiAp";
		VIOLET_LOG( "Measured Thickness -> {:.5f} mm", thickMm );
	}
	void appendFromInputs() {
		if ( !gui || !lens ) return;
		float rad = LENS_INF, thick = 0.0f, semiAp = 0.0f, ior = 1.0003f, abbe = 89.3f;
		if ( !parseFloat( gui->getString( "lensEntryWin", "inRadius" ), rad, true ) ) return;
		if ( !parseFloat( gui->getString( "lensEntryWin", "inThick" ), thick ) ) return;
		if ( !parseFloat( gui->getString( "lensEntryWin", "inSemiAp" ), semiAp ) ) return;

		const std::string rawIor = gui->getString( "lensEntryWin", "inIor" );
		if ( !rawIor.empty() && !parseFloat( rawIor, ior ) ) return;
		const std::string rawAbbe = gui->getString( "lensEntryWin", "inAbbe" );
		if ( !rawAbbe.empty() && !parseFloat( rawAbbe, abbe ) ) return;

		const std::string glassStr = gui->getString( "lensEntryWin", "inGlass" );
		const bool airMatch = ( std::abs( ior - 1.0003f ) <= 1e-4f || std::abs( ior - 1.0f ) <= 1e-5f ) && glassStr.empty();

		if ( airMatch ) {
			lens->addAir( rad, thick, semiAp );
		} else {
			lens->addElement( rad, thick, semiAp, ior, abbe, glassStr );
		}
		selectedRow = int( lens->interfaces.size() ) - 1;
		hasArcPtA = false;
		hasArcPtB = false;
		hasThickPtA = false;
		hasThickPtB = false;
		activeTool = refTool_e::PAN;
		for ( const char* fid : { "inRadius", "inThick", "inSemiAp", "inGlass" } )
			gui->setString( "lensEntryWin", fid, "" );
		gui->setString( "lensEntryWin", "inIor", "1.00030" );
		gui->setString( "lensEntryWin", "inAbbe", "89.30000" );
		gui->focusedInput = "inRadius";
	}

	void setActive( bool enable ) {
		active = enable;
		if ( !gui ) return;
		if ( auto* w1 = gui->getWindow( "lensTableWin" ) ) w1->visible = enable;
		if ( auto* w2 = gui->getWindow( "lensEntryWin" ) ) w2->visible = enable;
		if ( auto* w3 = gui->getWindow( "lensRefWin" ) ) w3->visible = enable;
		if ( enable ) {
			refreshDesignFiles();
			refreshPrescriptionFiles();
			if ( lens && !lens->interfaces.empty() ) {
				gui->setString( "lensTableWin", "inLensName", lens->name );
				gui->setString( "lensTableWin", "inLensSource", lens->source );
				fitLensToViewport();
			}
		} else {
			selectedRow = -1;
			panningCanvas = false;
			activeTool = refTool_e::PAN;
		}
	}

	bool isMouseOverAnyWindow( ivec2 mp ) const {
		if ( !gui ) return false;
		for ( const auto& w : gui->windows ) {
			if ( w.visible && mp.x >= w.x && mp.x < w.x + w.w && mp.y >= w.y && mp.y < w.y + w.h ) return true;
		}
		return false;
	}

	void update( const inputHandler_t& input, VkExtent2D extent, bool captureKbd, bool captureMouse ) {
		if ( !active || !gui || !lens ) return;
		( void )captureKbd;

		float parsedUnits = 0.0f;
		if ( parseFloat( gui->getString( "lensRefWin", "inScaleUnits" ), parsedUnits ) && parsedUnits > 0.0f ) {
			scaleUnitsVal = parsedUnits;
		}

		if ( auto* del = gui->findElem( "lensTableWin", "btnDeleteRow" ) ) {
			const bool hasSel = ( selectedRow >= 0 && selectedRow < int( lens->interfaces.size() ) );
			del->label = hasSel ? fmt::format( "Delete Row #{}", selectedRow + 1 ) : "Delete (Select Row Below)";
		}
		if ( auto* zBtn = gui->findElem( "lensRefWin", "btnPickZero" ) ) {
			zBtn->label = ( activeTool == refTool_e::PICK_ZERO ) ? ">> Click Zero on Image <<" : "Set Zero Point on Drawing";
		}
		if ( auto* sBtn = gui->findElem( "lensRefWin", "btnPickScale" ) ) {
			if ( activeTool == refTool_e::PICK_SCALE_A )
				sBtn->label = ">> Click Scale Start (1/2) <<";
			else if ( activeTool == refTool_e::PICK_SCALE_B )
				sBtn->label = ">> Click Scale End (2/2) <<";
			else
				sBtn->label = "Set Scale Endpoints (2 Clicks)";
		}

		if ( auto* aBtn = gui->findElem( "lensEntryWin", "btnPickArc" ) ) {
			if ( activeTool == refTool_e::PICK_ARC_VERTEX )
				aBtn->label = ">> Click Axis Crossing (1/2) <<";
			else if ( activeTool == refTool_e::PICK_ARC_RIM )
				aBtn->label = ">> Click Rim / Top Edge (2/2) <<";
			else
				aBtn->label = "Measure Arc (Axis + Rim Clicks)";
		}
		if ( auto* tBtn = gui->findElem( "lensEntryWin", "btnPickThick" ) ) {
			if ( activeTool == refTool_e::PICK_THICK_A )
				tBtn->label = ">> Click Axis Start (1/2) <<";
			else if ( activeTool == refTool_e::PICK_THICK_B )
				tBtn->label = ">> Click Axis End (2/2) <<";
			else
				tBtn->label = "Measure Thickness (2 Axis Clicks)";
		}
		const ivec2 mp = input.getMousePos();
		const int lmb = input.getState4( MOUSE_BUTTON_LEFT );
		const bool overW = captureMouse || isMouseOverAnyWindow( mp );

		if ( lmb == KEYSTATE_RISING ) {
			if ( mp.x >= yamlListBox.x && mp.x < yamlListBox.x + yamlListBox.z && mp.y >= yamlListBox.y && mp.y < yamlListBox.y + yamlListBox.w ) {
				const int idx = ( mp.y - yamlListBox.y ) / 16 - 1;
				if ( idx >= 0 && idx < int( prescriptionFiles.size() ) ) {
					const uint64_t nowMs = SDL_GetTicks();
					const bool isDbl = ( idx == lastClickedYamlIdx ) && ( ( nowMs - lastYamlClickMs ) <= 380u );
					selectedYamlIdx = idx;
					lastClickedYamlIdx = idx;
					lastYamlClickMs = nowMs;
					if ( isDbl ) loadPrescriptionFile( idx );
				}
			}
			if ( mp.x >= yamlLoadBtnRect.x && mp.x < yamlLoadBtnRect.x + yamlLoadBtnRect.z && mp.y >= yamlLoadBtnRect.y && mp.y < yamlLoadBtnRect.y + yamlLoadBtnRect.w ) {
				loadPrescriptionFile( selectedYamlIdx );
			}
			if ( mp.x >= yamlRefreshBtnRect.x && mp.x < yamlRefreshBtnRect.x + yamlRefreshBtnRect.z && mp.y >= yamlRefreshBtnRect.y && mp.y < yamlRefreshBtnRect.y + yamlRefreshBtnRect.w ) {
				refreshPrescriptionFiles();
			}
			if ( mp.x >= tableBox.x && mp.x < tableBox.x + tableBox.z && mp.y >= tableBox.y && mp.y < tableBox.y + tableBox.w ) {
				const int row = ( mp.y - tableBox.y ) / 16 - 2;
				if ( row >= 0 && row < int( lens->interfaces.size() ) ) {
					const uint64_t nowMs = SDL_GetTicks();
					const bool dbl = ( row == lastClickedTableRow ) && ( ( nowMs - lastTableClickMs ) <= 380u );
					selectedRow = lastClickedTableRow = row;
					lastTableClickMs = nowMs;
					if ( dbl && rowEditor ) rowEditor->openRow( row );
				}
			}
			for ( size_t b = 0; b < rotBtnRects.size(); ++b ) {
				const glm::ivec4& r = rotBtnRects[ b ];
				if ( mp.x >= r.x && mp.x < r.x + r.z && mp.y >= r.y && mp.y < r.y + r.w ) rotationDeg += ROT_STEPS[ b ];
			}
			if ( mp.x >= fileListBox.x && mp.x < fileListBox.x + fileListBox.z && mp.y >= fileListBox.y && mp.y < fileListBox.y + fileListBox.w ) {
				const int idx = ( mp.y - fileListBox.y ) / 16 - 2;
				if ( idx >= 0 && idx < int( designFiles.size() ) ) {
					const uint64_t nowMs = SDL_GetTicks();
					const bool isDbl = ( idx == lastClickedFileIdx ) && ( ( nowMs - lastFileClickMs ) <= 380u );
					selectedFileIdx = idx;
					lastClickedFileIdx = idx;
					lastFileClickMs = nowMs;
					if ( isDbl ) loadDesignFile( idx );
				}
			}
			if ( mp.x >= loadBtnRect.x && mp.x < loadBtnRect.x + loadBtnRect.z && mp.y >= loadBtnRect.y && mp.y < loadBtnRect.y + loadBtnRect.w ) {
				loadDesignFile( selectedFileIdx );
			}
			if ( mp.x >= clearBtnRect.x && mp.x < clearBtnRect.x + clearBtnRect.z && mp.y >= clearBtnRect.y && mp.y < clearBtnRect.y + clearBtnRect.w ) {
				if ( texMgr && refTexId != bindless::INVALID_HANDLE ) texMgr->remove( "LensDesignRef" );
				refTexId = bindless::INVALID_HANDLE;
				selectedFileIdx = -1;
				hasZero = false;
				hasScaleA = false;
				hasScaleB = false;
				activeTool = refTool_e::PAN;
			}
			if ( !overW ) {
				if ( activeTool == refTool_e::PICK_ZERO ) {
					zeroImgPos = screenToImagePlane( mp, extent );
					hasZero = true;
					activeTool = refTool_e::PAN;
				} else if ( activeTool == refTool_e::PICK_SCALE_A ) {
					scalePtA = screenToImagePlane( mp, extent );
					hasScaleA = true;
					activeTool = refTool_e::PICK_SCALE_B;
				} else if ( activeTool == refTool_e::PICK_SCALE_B ) {
					scalePtB = screenToImagePlane( mp, extent );
					hasScaleB = true;
					activeTool = refTool_e::PAN;
				} else if ( activeTool == refTool_e::PICK_ARC_VERTEX ) {
					const glm::vec2 pImg = screenToImagePlane( mp, extent );
					const bool isFirstElem = ( !lens || lens->interfaces.empty() );
					arcPtA = isFirstElem ? zeroImgPos : glm::vec2{ pImg.x, zeroImgPos.y };
					hasArcPtA = true;
					hasArcPtB = false;
					activeTool = refTool_e::PICK_ARC_RIM;
				} else if ( activeTool == refTool_e::PICK_ARC_RIM ) {
					arcPtB = screenToImagePlane( mp, extent );
					hasArcPtB = true;
					activeTool = refTool_e::PAN;
					deriveArcToInputs();
				} else if ( activeTool == refTool_e::PICK_THICK_A ) {
					const glm::vec2 pImg = screenToImagePlane( mp, extent );
					thickPtA = { pImg.x, zeroImgPos.y };
					hasThickPtA = true;
					hasThickPtB = false;
					activeTool = refTool_e::PICK_THICK_B;
				} else if ( activeTool == refTool_e::PICK_THICK_B ) {
					const glm::vec2 pImg = screenToImagePlane( mp, extent );
					thickPtB = { pImg.x, zeroImgPos.y };
					hasThickPtB = true;
					activeTool = refTool_e::PAN;
					deriveThicknessToInput();
				} else {
					panningCanvas = true;
				}
			}
		}
		if ( lmb == KEYSTATE_FALLING || lmb == KEYSTATE_OFF ) panningCanvas = false;

		if ( panningCanvas && lmb == KEYSTATE_ON ) {
			const vec2 delta = input.getMouseDelta();
			const float h = float( std::max( 1u, extent.height ) );
			panOffset += vec2( delta.x / h, delta.y / h );
		}

		if ( !overW ) {
			const float wheel = input.getMouseWheel().y;
			if ( std::abs( wheel ) > 0.01f ) {
				const glm::vec2 cursorView = screenToView( mp, extent );
				const glm::vec2 anchor = ( cursorView - panOffset ) / std::max( 0.05f, zoomLevel );
				zoomLevel = std::clamp( zoomLevel * std::pow( 1.15f, wheel ), 0.10f, 20.0f );
				panOffset = cursorView - anchor * zoomLevel;
			}
		}
	}

	void drawPrescriptionTable( win98Manager_t& mgr, textLayer_t* lyr ) {
		auto* w = mgr.getWindow( "lensTableWin" );
		if ( !w || !lyr || !lens ) return;

		const int col0 = 2;
		const int boxX = w->x + 16;
		const int fullW = w->w - 32;
		const int statsW = 264;
		const int leftTopW = std::max( 320, fullW - statsW - 10 );
		const int statsX = boxX + leftTopW + 10;

		// Trim top Win98 input/button quads to leftTopW so they sit cleanly beside the stats panel
		const int yListRow = 14;
		const int yListY = w->y + 8 + yListRow * 16;
		const int yListH = 80;
		const int yBtnRowInt = yListRow + 5;
		const int yBtnY = w->y + 8 + yBtnRowInt * 16 - 4;
		for ( size_t i = mgr.quads.size(); i > 0; --i ) {
			auto& q = mgr.quads[ i - 1 ];
			if ( int( q.rectPx.x ) == boxX && int( q.rectPx.y ) < yListY && int( q.rectPx.z ) == fullW ) {
				q.rectPx.z = float( leftTopW );
			}
		}

		// Right-hand System Stats panel
		const int statsY = w->y + 8 + 2 * 16 - 4;
		const int statsH = ( yBtnY + 22 ) - statsY;
		drawLensStatsBox( mgr, lyr, *lens, w->x, statsX, statsY, statsW, statsH, 2u, w->basePickId + 48u );

		// Top YAML prescription browser (left column)
		yamlListBox = { boxX, yListY, leftTopW, yListH };
		mgr.pushQuad( float( boxX ), float( yListY ), float( leftTopW ), float( yListH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 50u );
		lyr->writeString( { uint32_t( col0 ), uint32_t( yListRow ) }, "Saved Prescriptions (*.yaml):", { 165, 200, 245 } );
		if ( prescriptionFiles.empty() ) {
			lyr->writeString( { uint32_t( col0 ), uint32_t( yListRow + 1 ) }, "no prescription yaml files found", { 160, 165, 185 } );
		} else {
			for ( int i = 0; i < int( prescriptionFiles.size() ) && ( i + 1 ) < 5; ++i ) {
				const bool isSel = ( i == selectedYamlIdx );
				const int rowY = yListY + ( i + 1 ) * 16;
				if ( isSel ) {
					mgr.pushQuad( float( boxX + 3 ), float( rowY ), float( leftTopW - 6 ), 16.0f, { 0.16f, 0.28f, 0.56f, 1.0f }, 0u, w->basePickId + 51u + uint32_t( i ) );
				}
				lyr->writeString( { uint32_t( col0 ), uint32_t( yListRow + i + 1 ) }, prescriptionFiles[ i ].filename().string(), isSel ? glm::ivec3{ 255, 255, 255 } : glm::ivec3{ 215, 225, 240 } );
			}
		}

		const int halfW = ( leftTopW - 6 ) / 2;
		yamlLoadBtnRect = { boxX, yBtnY, halfW, 22 };
		yamlRefreshBtnRect = { boxX + halfW + 6, yBtnY, leftTopW - halfW - 6, 22 };
		mgr.pushQuad( float( yamlLoadBtnRect.x ), float( yamlLoadBtnRect.y ), float( yamlLoadBtnRect.z ), float( yamlLoadBtnRect.w ), { 0.75f, 0.75f, 0.75f, 1.0f }, 1u, w->basePickId + 60u );
		mgr.pushQuad( float( yamlRefreshBtnRect.x ), float( yamlRefreshBtnRect.y ), float( yamlRefreshBtnRect.z ), float( yamlRefreshBtnRect.w ), { 0.75f, 0.75f, 0.75f, 1.0f }, 1u, w->basePickId + 61u );
		const uint32_t yBtnRow = uint32_t( yBtnRowInt );
		const uint32_t ylCol = uint32_t( std::max( 0, ( yamlLoadBtnRect.x - ( w->x + 8 ) + 12 ) / 8 ) );
		const uint32_t yrCol = uint32_t( std::max( 0, ( yamlRefreshBtnRect.x - ( w->x + 8 ) + 12 ) / 8 ) );
		lyr->writeString( { ylCol, yBtnRow }, "Load Selected YAML", { 15, 15, 20 } );
		lyr->writeString( { yrCol, yBtnRow }, "Refresh YAML List", { 15, 15, 20 } );

		// Full-width bottom prescription table
		const int startRow = 21;
		const int boxY = w->y + 8 + startRow * 16;
		const int boxH = std::max( 64, ( w->y + w->h - 14 ) - boxY );
		tableBox = { boxX, boxY, fullW, boxH };
		drawLensTableBox( mgr, lyr, *lens, boxX, boxY, fullW, boxH, startRow, col0, selectedRow, w->basePickId + 64u );
	}
	void drawRefWindowContents( win98Manager_t& mgr, textLayer_t* lyr ) {
		auto* w = mgr.getWindow( "lensRefWin" );
		if ( !w || !lyr ) return;

		const int rotRow = 16;
		const int rotY = w->y + 8 + rotRow * 16 - 4;
		const int btnW = 38;
		const int btnH = 22;
		const int gap = 4;
		const int readoutW = 76;
		int curX = w->x + 16;

		for ( int b = 0; b < 6; ++b ) {
			if ( b == 3 ) {
				mgr.pushQuad( float( curX ), float( rotY ), float( readoutW ), float( btnH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 90u );
				const std::string degStr = fmt::format( "{:>6.1f}d", rotationDeg );
				const uint32_t rCol = uint32_t( std::max( 0, ( curX - ( w->x + 8 ) + 6 ) / 8 ) );
				lyr->writeString( { rCol, uint32_t( rotRow ) }, degStr, { 225, 238, 255 } );
				curX += readoutW + gap;
			}
			rotBtnRects[ b ] = { curX, rotY, btnW, btnH };
			mgr.pushQuad( float( curX ), float( rotY ), float( btnW ), float( btnH ), { 0.75f, 0.75f, 0.75f, 1.0f }, 1u, w->basePickId + 80u + uint32_t( b ) );
			const uint32_t bCol = uint32_t( std::max( 0, ( curX - ( w->x + 8 ) + 6 ) / 8 ) );
			lyr->writeString( { bCol, uint32_t( rotRow ) }, ROT_LABELS[ b ], { 15, 15, 20 } );
			curX += btnW + gap;
		}

		const int startRow = 18;
		const int boxX = w->x + 16;
		const int boxY = w->y + 8 + startRow * 16;
		const int boxW = w->w - 32;
		const int btnRowH = 26;
		const int maxListRows = std::max( 3, ( ( w->y + w->h - 44 ) - boxY ) / 16 );
		const int boxH = maxListRows * 16;
		fileListBox = { boxX, boxY, boxW, boxH };
		const int btnTextRowI = startRow + maxListRows;
		const int btnY = w->y + 8 + btnTextRowI * 16 - 2;
		const int halfW = ( boxW - 6 ) / 2;
		loadBtnRect = { boxX, btnY, halfW, 24 };
		clearBtnRect = { boxX + halfW + 6, btnY, boxW - halfW - 6, 24 };

		mgr.pushQuad( float( loadBtnRect.x ), float( loadBtnRect.y ), float( loadBtnRect.z ), float( loadBtnRect.w ), { 0.75f, 0.75f, 0.75f, 1.0f }, 1u, w->basePickId + 120u );
		mgr.pushQuad( float( clearBtnRect.x ), float( clearBtnRect.y ), float( clearBtnRect.z ), float( clearBtnRect.w ), { 0.75f, 0.75f, 0.75f, 1.0f }, 1u, w->basePickId + 121u );

		const uint32_t btnTextRow = uint32_t( btnTextRowI );
		const uint32_t c1Col = uint32_t( std::max( 0, ( loadBtnRect.x - ( w->x + 8 ) + 12 ) / 8 ) );
		const uint32_t c2Col = uint32_t( std::max( 0, ( clearBtnRect.x - ( w->x + 8 ) + 12 ) / 8 ) );
		lyr->writeString( { c1Col, btnTextRow }, "Load Selected", { 15, 15, 20 } );
		lyr->writeString( { c2Col, btnTextRow }, "Clear Image", { 15, 15, 20 } );

		mgr.pushQuad( float( boxX ), float( boxY ), float( boxW ), float( boxH ), { 0.05f, 0.05f, 0.08f, 1.0f }, 2u, w->basePickId + 96u );

		const int col0 = 2;
		const int maxRows = std::max( 3, boxH / 16 );
		const float mmPerUnit = unitsPerImageUnit();
		const std::string calStr = ( mmPerUnit > 0.0f ) ? fmt::format( "{:.2f} mm/u", mmPerUnit ) : "unscaled";
		lyr->writeString( { uint32_t( col0 ), uint32_t( startRow ) }, fmt::format( "Zoom: {:4.2f}x | Zero: {} | {}", zoomLevel, hasZero ? "SET" : "---", calStr ), { 165, 200, 245 } );
		lyr->writeString( { uint32_t( col0 ), uint32_t( startRow + 1 ) }, "Double-click file or click Load:", { 130, 155, 195 } );

		if ( designFiles.empty() ) {
			lyr->writeString( { uint32_t( col0 ), uint32_t( startRow + 2 ) }, "no image files found", { 160, 165, 185 } );
			return;
		}

		for ( int i = 0; i < int( designFiles.size() ) && ( i + 2 ) < maxRows; ++i ) {
			const bool isSel = ( i == selectedFileIdx );
			const int rowY = boxY + ( i + 2 ) * 16;
			if ( isSel ) {
				mgr.pushQuad( float( boxX + 3 ), float( rowY ), float( boxW - 6 ), 16.0f, { 0.16f, 0.28f, 0.56f, 1.0f }, 0u, w->basePickId + 97u + uint32_t( i ) );
			}
			lyr->writeString( { uint32_t( col0 ), uint32_t( startRow + i + 2 ) }, designFiles[ i ].filename().string(), isSel ? glm::ivec3{ 255, 255, 255 } : glm::ivec3{ 215, 225, 240 } );
		}
	}

	void renderBackground( VkCommandBuffer cmd, pipelineManager_t& pipelines, VkDevice device, descriptorAllocator_t& alloc, VkExtent2D extent, uint32_t seed, uint32_t frame ) {
		if ( refUbo.info.pMappedData ) {
			refPreviewUbo_t data{};
			const uint32_t flags = ( hasScaleA ? 1u : 0u ) | ( hasScaleB ? 2u : 0u ) | ( hasArcPtA ? 4u : 0u ) | ( hasArcPtB ? 8u : 0u ) | ( hasThickPtA ? 16u : 0u ) | ( hasThickPtB ? 32u : 0u );
			data.panZoomAngle = glm::vec4( panOffset.x, panOffset.y, zoomLevel, glm::radians( rotationDeg ) );
			data.texInfo = glm::uvec4( refTexId, refTexId != bindless::INVALID_HANDLE ? 1u : 0u, extent.width, extent.height );
			data.zeroMarker = glm::vec4( zeroImgPos.x, zeroImgPos.y, hasZero ? 1.0f : 0.0f, float( flags ) );
			data.scaleMarkers = glm::vec4( scalePtA.x, scalePtA.y, scalePtB.x, scalePtB.y );
			if ( hasThickPtA ) {
				data.interfaces[ 30 ].frontCauchyA = thickPtA.x;
				data.interfaces[ 30 ].frontCauchyB = thickPtA.y;
				data.interfaces[ 30 ].backCauchyA = thickPtB.x;
				data.interfaces[ 30 ].backCauchyB = thickPtB.y;
			}
			if ( hasArcPtA ) {
				data.interfaces[ 31 ].frontCauchyA = arcPtA.x;
				data.interfaces[ 31 ].frontCauchyB = arcPtA.y;
				data.interfaces[ 31 ].backCauchyA = arcPtB.x;
				data.interfaces[ 31 ].backCauchyB = arcPtB.y;
			}
			const float mmPerUnit = unitsPerImageUnit();
			const float imgUnitsMm = ( mmPerUnit > 1e-6f ) ? ( 1.0f / mmPerUnit ) : 0.0045f;
			if ( lens ) {
				const gpuLensDescription_t packed = lens->packGpuDescription();
				const bool lastIsAir = !lens->interfaces.empty() && lens->interfaces.back().isAir;
				const bool showFilm = lastIsAir && gui && ( gui->getInt( "lensRefWin", "chkShowFilm" ) != 0 );
				data.lensOverlay = glm::vec4( imgUnitsMm, packed.numElements, float( selectedRow ), hasZero ? 1.0f : 0.0f );
				data.filmMeta = glm::vec4( packed.totalSystemThickness, packed.maxSemiAperture, std::max( 4.0f, packed.filmSize.y * 0.5f ), showFilm ? 1.0f : 0.0f );
				std::memcpy( data.interfaces, packed.interfaces, sizeof( data.interfaces ) );
				if ( hasThickPtA ) {
					data.interfaces[ 30 ].frontCauchyA = thickPtA.x;
					data.interfaces[ 30 ].frontCauchyB = thickPtA.y;
					data.interfaces[ 30 ].backCauchyA = thickPtB.x;
					data.interfaces[ 30 ].backCauchyB = thickPtB.y;
				}
				if ( hasArcPtA ) {
					data.interfaces[ 31 ].frontCauchyA = arcPtA.x;
					data.interfaces[ 31 ].frontCauchyB = arcPtA.y;
					data.interfaces[ 31 ].backCauchyA = arcPtB.x;
					data.interfaces[ 31 ].backCauchyB = arcPtB.y;
				}
			}
			std::memcpy( refUbo.info.pMappedData, &data, sizeof( data ) );
		}
		if ( auto* pipe = pipelines.get( "LensRefPreview" ) ) {
			pipe->invoke( cmd, device, alloc, seed, frame );
		}
		vk::transitionImage( cmd, *gui->drawImage, VK_IMAGE_LAYOUT_GENERAL );
	}

	void shutdown() {
		if ( vkCtx && refUbo.buffer != VK_NULL_HANDLE ) {
			vkCtx->destroyBuffer( refUbo );
			refUbo = {};
		}
	}
};

#endif
