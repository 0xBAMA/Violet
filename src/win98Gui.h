#ifndef WIN98GUI_H
#define WIN98GUI_H

#include "inputHandler.h"
#include "textRenderer.h"
#include "vk/pipelineManager.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <glm/glm.hpp>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

enum win98QuadStyle_e : uint32_t { WIN98_STYLE_FLAT = 0u, WIN98_STYLE_RAISED = 1u, WIN98_STYLE_SUNKEN = 2u, WIN98_STYLE_FRAME = 3u, WIN98_STYLE_TITLE_GRAD = 4u, WIN98_STYLE_RADIO = 5u, WIN98_STYLE_SPRITE = 6u, WIN98_STYLE_DIAG_STRIPE = 7u, WIN98_STYLE_SUBPICK_TEX = 0xFEu };
enum win98QuadGradMode_e : uint32_t { WIN98_GRAD_NONE = 0u, WIN98_GRAD_LINEAR_X = 1u, WIN98_GRAD_RADIAL = 2u, WIN98_GRAD_TEXTURED = 3u };
struct alignas( 16 ) win98Quad_t {
	glm::vec4 rectPx;
	glm::vec4 color;
	glm::uvec4 meta;
	static win98Quad_t makeTextured( glm::vec4 rect, uint32_t basePick, uint32_t colorTexId, uint32_t subPickTexId = bindless::INVALID_HANDLE, float v0 = 0.0f, float v1 = 1.0f ) {
		const uint32_t u0 = uint32_t( std::clamp( v0, 0.0f, 1.0f ) * 65535.0f );
		const uint32_t u1 = uint32_t( std::clamp( v1, 0.0f, 1.0f ) * 65535.0f );
		const bool hasSub = ( subPickTexId != bindless::INVALID_HANDLE );
		const uint32_t metaX = hasSub ? ( WIN98_STYLE_SUBPICK_TEX | ( ( subPickTexId & 0xFFFFu ) << 8u ) ) : ( WIN98_STYLE_SPRITE | ( u1 << 16u ) );
		return { rect, { 1.0f, 1.0f, 1.0f, 1.0f }, { metaX, basePick, WIN98_GRAD_TEXTURED | ( u0 << 16u ), colorTexId } };
	}
};

enum class win98ElemType_e { LABEL, BUTTON, NAV_BUTTON, CHECKBOX, RADIO, SLIDER_FLOAT, SLIDER_INT, TEXT_INPUT, DROPDOWN, PROGRESS, SEPARATOR, PICK_INSPECTOR };

struct win98Element_t {
	std::string id, label, group;
	win98ElemType_e type = win98ElemType_e::LABEL;
	int tab = 0;
	uint32_t spriteId = 0;
	float fVal = 0.0f, fMin = 0.0f, fMax = 1.0f;
	int iVal = 0, iMin = 0, iMax = 10;
	bool bVal = false, open = false;
	std::string sVal;
	std::vector< std::string > options;
	std::function< void() > onClick;
	uint32_t pickId = 0u, pickSpan = 1u;
	glm::ivec4 bounds{ 0 };
};

struct win98Window_t {
	std::string id, title = "Tool Window";
	int x = 60, y = 60, w = 340, h = 380;
	bool visible = true;
	bool closeable = true;
	bool resizable = false;
	bool dragTitleOnly = false;
	int minW = 240, minH = 180;
	int activeTab = 0;
	std::vector< std::string > tabs;
	std::vector< win98Element_t > elements;
	uint32_t basePickId = 1;
	glm::ivec4 titleBar{ 0 }, closeBtn{ 0 };
	std::function< void( struct win98Manager_t&, textLayer_t* ) > customDraw;
};

struct win98Manager_t {
	vulkanContext_t* vkCtx = nullptr;
	pipelineManager_t* pipelines = nullptr;
	textRenderer_t* text = nullptr;
	allocatedImage_t *drawImage = nullptr, *pickImage = nullptr, *depthImage = nullptr;
	allocatedBuffer_t quadBuffers[ FRAME_OVERLAP ]{}, pickStage{};
	uint32_t capacities[ FRAME_OVERLAP ]{}, quadCount = 0, activeSlot = 0;
	std::vector< win98Quad_t > quads;
	std::vector< win98Window_t > windows;
	int dragWin = -1, activePick = 0, resizeWin = -1, splitDragWin = -1;
	ivec2 dragOff{ 0, 0 }, resizeStartSize{ 0, 0 };
	std::string focusedInput, splitDragElem;
	std::function< void( VkCommandBuffer, frameData_t& ) > postRender;

	void init( vulkanContext_t* ctx, pipelineManager_t* pm, textRenderer_t* tr, allocatedImage_t* c, allocatedImage_t* p, allocatedImage_t* d ) {
		vkCtx = ctx;
		pipelines = pm;
		text = tr;
		drawImage = c;
		pickImage = p;
		depthImage = d;
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s )
			ensureCapacity( s, 512 );
		pickStage = vkCtx->createBuffer( 64, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU, "Win98PickStage" );
		rasterConfig_t cfg{};
		cfg.name = "Core_Win98Gui";
		cfg.shaderPathVert = PROJECT_ROOT_DIR "/shaders/core/win98.vert";
		cfg.shaderPathFrag = PROJECT_ROOT_DIR "/shaders/core/win98.frag";
		cfg.drawImage = drawImage;
		cfg.pickImage = pickImage;
		cfg.depthImage = depthImage;
		cfg.blendMode = blendMode_t::ALPHA;
		cfg.depthTest = cfg.depthWrite = false;
		cfg.descriptors = { { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, 0, [ this ]() { return resource_t( quadBuffers[ activeSlot ].buffer ); } } };
		pipelines->add( cfg );
	}

	void ensureCapacity( uint32_t slot, uint32_t n ) {
		if ( n <= capacities[ slot ] && quadBuffers[ slot ].buffer != VK_NULL_HANDLE ) return;
		uint32_t nc = std::max( 512u, capacities[ slot ] );
		while ( nc < n )
			nc *= 2u;
		if ( quadBuffers[ slot ].buffer != VK_NULL_HANDLE ) vkCtx->deferDestroyBuffer( quadBuffers[ slot ] );
		quadBuffers[ slot ] = vkCtx->createBuffer( size_t( nc ) * sizeof( win98Quad_t ), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU, "Core_Win98Quads" );
		capacities[ slot ] = nc;
	}

	void syncWindowZOrders() {
		if ( !text ) return;
		for ( size_t i = 0; i < windows.size(); ++i )
			if ( auto* lyr = text->getLayer( "win98_" + windows[ i ].id ) ) lyr->zOrder = 60 + int( i );
	}

	int bringToFront( int wi ) {
		if ( wi < 0 || wi >= int( windows.size() ) - 1 ) return wi;
		win98Window_t top = std::move( windows[ wi ] );
		windows.erase( windows.begin() + wi );
		windows.push_back( std::move( top ) );
		syncWindowZOrders();
		return int( windows.size() ) - 1;
	}

	static void fitWindowToContent( win98Window_t& win ) {
		constexpr int glyphWidth = 8;
		constexpr int glyphHeight = 16;
		int tabCount = int( win.tabs.size() );
		int tabRows = ( tabCount == 0 ) ? 0 : ( tabCount > 4 ? 2 : 1 );
		int startRow = ( tabRows > 0 ) ? ( 3 + tabRows * 2 ) : 2;
		int maxEndRow = startRow;
		int maxChars = int( win.title.size() ) + 6;
		int numTabs = std::max( 1, tabCount );

		for ( int tabIdx = 0; tabIdx < numTabs; ++tabIdx ) {
			int curRow = startRow;
			for ( size_t elemIdx = 0; elemIdx < win.elements.size(); ++elemIdx ) {
				const auto& elem = win.elements[ elemIdx ];
				if ( tabCount > 0 && elem.tab != tabIdx ) continue;
				int labelChars = int( elem.label.size() ) + 6;
				if ( elem.type == win98ElemType_e::SLIDER_FLOAT || elem.type == win98ElemType_e::SLIDER_INT ) labelChars += 8;
				maxChars = std::max( maxChars, labelChars );

				if ( elem.type == win98ElemType_e::NAV_BUTTON ) {
					if ( elemIdx + 1 >= win.elements.size() || win.elements[ elemIdx + 1 ].type != win98ElemType_e::NAV_BUTTON ) curRow += 2;
				} else if ( elem.type == win98ElemType_e::LABEL ) {
					bool nextIsLabel = ( elemIdx + 1 < win.elements.size() && win.elements[ elemIdx + 1 ].type == win98ElemType_e::LABEL && ( tabCount == 0 || win.elements[ elemIdx + 1 ].tab == tabIdx ) );
					curRow += nextIsLabel ? 1 : 2;
				} else if ( elem.type == win98ElemType_e::SEPARATOR ) {
					curRow += 1;
				} else if ( elem.type == win98ElemType_e::SLIDER_FLOAT || elem.type == win98ElemType_e::SLIDER_INT ) {
					curRow += 3;
				} else if ( elem.type == win98ElemType_e::PICK_INSPECTOR ) {
					curRow += 12;
				} else {
					curRow += 2;
				}
			}
			maxEndRow = std::max( maxEndRow, curRow );
		}

		win.w = std::max( win.w, maxChars * glyphWidth + 36 );
		win.h = std::max( win.h, 8 + maxEndRow * glyphHeight + 12 );
	}

	win98Window_t& addWindow( win98Window_t win ) {
		fitWindowToContent( win );
		win.basePickId = uint32_t( windows.size() + 1 ) * 4096u;
		if ( text && text->fonts.count( "term" ) ) text->addLayer( "win98_" + win.id, "term", { 0, 0 }, 60 + int( windows.size() ) );
		windows.push_back( std::move( win ) );
		syncWindowZOrders();
		return windows.back();
	}

	win98Window_t* getWindow( const std::string& id ) {
		for ( auto& w : windows )
			if ( w.id == id ) return &w;
		return nullptr;
	}

	win98Element_t* findElem( const std::string& winId, const std::string& elemId ) {
		if ( auto* w = getWindow( winId ) )
			for ( auto& e : w->elements )
				if ( e.id == elemId ) return &e;
		return nullptr;
	}

	void bindButton( const std::string& w, const std::string& e, std::function< void() > fn ) {
		if ( auto* el = findElem( w, e ) ) el->onClick = std::move( fn );
	}
	float getFloat( const std::string& w, const std::string& e ) {
		auto* el = findElem( w, e );
		return el ? el->fVal : 0.0f;
	}
	void setFloat( const std::string& w, const std::string& e, float v ) {
		if ( auto* el = findElem( w, e ) ) el->fVal = std::clamp( v, el->fMin, el->fMax );
	}
	int getInt( const std::string& w, const std::string& e ) {
		auto* el = findElem( w, e );
		return el ? ( ( el->type == win98ElemType_e::DROPDOWN || el->type == win98ElemType_e::RADIO || el->type == win98ElemType_e::SLIDER_INT ) ? el->iVal : int( el->bVal ) ) : 0;
	}
	void setInt( const std::string& w, const std::string& e, int v ) {
		if ( auto* el = findElem( w, e ) ) {
			el->iVal = v;
			el->bVal = ( v != 0 );
		}
	}
	std::string getString( const std::string& w, const std::string& e ) {
		auto* el = findElem( w, e );
		return el ? el->sVal : "";
	}
	void setString( const std::string& w, const std::string& e, const std::string& v ) {
		if ( auto* el = findElem( w, e ) ) el->sVal = v;
	}

	bool loadYaml( const std::string& path ) {
		std::ifstream f( path );
		if ( !f.is_open() ) return false;
		win98Window_t win{};
		win.id = "yamlWin";
		win98Element_t cur{};
		bool inElem = false;
		auto flushElem = [ & ]() {
			if ( inElem ) {
				win.elements.push_back( cur );
				cur = {};
				inElem = false;
			}
		};
		std::string line;
		while ( std::getline( f, line ) ) {
			size_t ind = line.find_first_not_of( " \t\r\n" );
			if ( ind == std::string::npos || line[ ind ] == '#' ) continue;
			std::string s = line.substr( ind, line.find_last_not_of( " \t\r\n" ) - ind + 1 );
			if ( s.rfind( "- ", 0 ) == 0 ) {
				flushElem();
				inElem = true;
				s = s.substr( 2 );
			}
			auto c = s.find( ':' );
			if ( c == std::string::npos ) continue;
			std::string k = s.substr( 0, c ), v = c + 1 < s.size() ? s.substr( c + 1 ) : "";
			size_t vi = v.find_first_not_of( " \t" );
			v = vi == std::string::npos ? "" : v.substr( vi );
			if ( v.size() >= 2 && ( v.front() == '"' || v.front() == '\'' ) ) v = v.substr( 1, v.size() - 2 );
			if ( !inElem ) {
				if ( k == "id" )
					win.id = v;
				else if ( k == "title" )
					win.title = v;
				else if ( k == "x" )
					win.x = std::stoi( v );
				else if ( k == "y" )
					win.y = std::stoi( v );
				else if ( k == "w" )
					win.w = std::stoi( v );
				else if ( k == "h" )
					win.h = std::stoi( v );
				else if ( k == "tabs" ) {
					std::stringstream ss( v );
					std::string t;
					while ( std::getline( ss, t, ',' ) )
						win.tabs.push_back( t );
				}
			} else {
				if ( k == "id" )
					cur.id = v;
				else if ( k == "label" )
					cur.label = v;
				else if ( k == "group" )
					cur.group = v;
				else if ( k == "tab" )
					cur.tab = std::stoi( v );
				else if ( k == "sprite" )
					cur.spriteId = uint32_t( std::stoi( v ) );
				else if ( k == "min" ) {
					cur.fMin = std::stof( v );
					cur.iMin = int( cur.fMin );
				} else if ( k == "max" ) {
					cur.fMax = std::stof( v );
					cur.iMax = int( cur.fMax );
				} else if ( k == "val" ) {
					cur.fVal = std::stof( v );
					cur.iVal = int( cur.fVal );
					cur.bVal = ( cur.iVal != 0 );
				} else if ( k == "text" )
					cur.sVal = v;
				else if ( k == "options" ) {
					std::stringstream ss( v );
					std::string o;
					while ( std::getline( ss, o, ',' ) )
						cur.options.push_back( o );
				} else if ( k == "type" ) {
					if ( v == "button" )
						cur.type = win98ElemType_e::BUTTON;
					else if ( v == "nav" )
						cur.type = win98ElemType_e::NAV_BUTTON;
					else if ( v == "checkbox" )
						cur.type = win98ElemType_e::CHECKBOX;
					else if ( v == "radio" )
						cur.type = win98ElemType_e::RADIO;
					else if ( v == "slider" )
						cur.type = win98ElemType_e::SLIDER_FLOAT;
					else if ( v == "sliderInt" )
						cur.type = win98ElemType_e::SLIDER_INT;
					else if ( v == "input" )
						cur.type = win98ElemType_e::TEXT_INPUT;
					else if ( v == "dropdown" )
						cur.type = win98ElemType_e::DROPDOWN;
					else if ( v == "progress" )
						cur.type = win98ElemType_e::PROGRESS;
					else if ( v == "separator" )
						cur.type = win98ElemType_e::SEPARATOR;
				}
			}
		}
		flushElem();
		addWindow( std::move( win ) );
		return true;
	}

	static glm::ivec3 hashPickRgb( uint32_t id ) {
		if ( id == 0u ) return { 30, 26, 44 };
		uint32_t h = id * 747796405u + 2891336453u;
		h = ( ( h >> ( ( h >> 28u ) + 4u ) ) ^ h ) * 277803737u;
		h = ( h >> 22u ) ^ h;
		float hue = float( h & 0xFFFFu ) / 65535.0f;
		float sat = 0.72f + 0.24f * float( ( h >> 16u ) & 0xFFu ) / 255.0f;
		auto ch = [ & ]( float off ) {
			float v = std::clamp( std::abs( std::fmod( hue * 6.0f + off, 6.0f ) - 3.0f ) - 1.0f, 0.0f, 1.0f );
			return int( std::round( glm::mix( 0.92f, v, sat ) * 255.0f ) );
		};
		return { ch( 0.0f ), ch( 4.0f ), ch( 2.0f ) };
	}

	bool wantCaptureKeyboard() const {
		if ( focusedInput.empty() ) return false;
		for ( const auto& w : windows ) {
			if ( !w.visible ) continue;
			for ( const auto& e : w.elements )
				if ( e.id == focusedInput && e.type == win98ElemType_e::TEXT_INPUT ) return true;
		}
		return false;
	}

	bool wantCaptureMouse( ivec2 mp ) const {
		if ( dragWin >= 0 || resizeWin >= 0 || splitDragWin >= 0 || activePick != 0 ) return true;
		for ( const auto& w : windows ) {
			if ( !w.visible ) continue;
			if ( mp.x >= w.x && mp.x < w.x + w.w && mp.y >= w.y && mp.y < w.y + w.h ) return true;
			for ( const auto& e : w.elements ) {
				if ( e.type == win98ElemType_e::DROPDOWN && e.open ) {
					const int dropH = 20 + int( e.options.size() ) * 16;
					if ( mp.x >= e.bounds.x && mp.x < e.bounds.x + e.bounds.z && mp.y >= e.bounds.y && mp.y < e.bounds.y + dropH ) return true;
				}
			}
		}
		return false;
	}

	void pushQuad( float x, float y, float w, float h, glm::vec4 col, uint32_t style, uint32_t pick = 0, uint32_t grad = 0, uint32_t pickSpan = 1 ) { quads.push_back( { { x, y, w, h }, col, { style, pick, grad, pickSpan } } ); }
	void update( float, const inputHandler_t& in, VkExtent2D ext, bool consoleOpen ) {
		if ( consoleOpen || windows.empty() ) return;
		ivec2 mp = in.getMousePos();
		int lmb = in.getState4( MOUSE_BUTTON_LEFT );
		auto inBox = [ & ]( glm::ivec4 b ) { return mp.x >= b.x && mp.x < b.x + b.z && mp.y >= b.y && mp.y < b.y + b.w; };

		if ( lmb == KEYSTATE_FALLING || lmb == KEYSTATE_OFF ) {
			dragWin = -1;
			resizeWin = -1;
			splitDragWin = -1;
			splitDragElem.clear();
			activePick = 0;
		}
		if ( splitDragWin >= 0 && splitDragWin < int( windows.size() ) && lmb == KEYSTATE_ON ) {
			if ( auto* se = findElem( windows[ splitDragWin ].id, splitDragElem ) ) se->fVal = std::clamp( float( mp.x - se->bounds.x ) / float( std::max( 1, se->bounds.z ) ), 0.20f, 0.80f );
			return;
		}
		if ( resizeWin >= 0 && lmb == KEYSTATE_ON ) {
			auto& rw = windows[ resizeWin ];
			rw.w = std::clamp( resizeStartSize.x + ( mp.x - dragOff.x ), rw.minW, std::max( rw.minW, int( ext.width ) - rw.x ) );
			rw.h = std::clamp( resizeStartSize.y + ( mp.y - dragOff.y ), rw.minH, std::max( rw.minH, int( ext.height ) - rw.y ) );
			return;
		}
		if ( dragWin >= 0 && lmb == KEYSTATE_ON ) {
			windows[ dragWin ].x = std::clamp( mp.x - dragOff.x, 0, std::max( 0, int( ext.width ) - 80 ) );
			windows[ dragWin ].y = std::clamp( mp.y - dragOff.y, -windows[ dragWin ].h + 24, std::max( 0, int( ext.height ) - 30 ) );
			return;
		}
		if ( lmb == KEYSTATE_RISING ) {
			for ( int wi = int( windows.size() ) - 1; wi >= 0; --wi ) {
				auto& w = windows[ wi ];
				if ( !w.visible ) continue;
				for ( auto& e : w.elements ) {
					if ( e.type != win98ElemType_e::DROPDOWN || !e.open ) continue;
					if ( !w.tabs.empty() && e.tab != w.activeTab ) {
						e.open = false;
						continue;
					}
					if ( inBox( e.bounds ) ) {
						e.open = false;
						return;
					}
					for ( size_t oi = 0; oi < e.options.size(); ++oi ) {
						glm::ivec4 ob{ e.bounds.x, e.bounds.y + 20 + int( oi ) * 16, e.bounds.z, 16 };
						if ( inBox( ob ) ) {
							e.iVal = int( oi );
							e.open = false;
							return;
						}
					}
					e.open = false;
					return;
				}
			}
		}
		for ( int wi = int( windows.size() ) - 1; wi >= 0; --wi ) {
			auto& w = windows[ wi ];
			if ( !w.visible ) continue;
			if ( w.closeable && lmb == KEYSTATE_RISING && inBox( w.closeBtn ) ) {
				w.visible = false;
				return;
			}
			if ( w.resizable && lmb == KEYSTATE_RISING && inBox( { w.x + w.w - 18, w.y + w.h - 18, 18, 18 } ) ) {
				wi = bringToFront( wi );
				resizeWin = wi;
				dragOff = mp;
				resizeStartSize = { windows[ wi ].w, windows[ wi ].h };
				return;
			}
			if ( lmb == KEYSTATE_RISING && inBox( w.titleBar ) ) {
				wi = bringToFront( wi );
				dragWin = wi;
				dragOff = { mp.x - windows[ wi ].x, mp.y - windows[ wi ].y };
				return;
			}
			int tabCount = int( w.tabs.size() );
			if ( tabCount > 0 ) {
				int rows = tabCount > 4 ? 2 : 1, perRow = ( tabCount + rows - 1 ) / rows;
				int tw = std::max( 4, ( ( w.w - 16 ) / 8 ) / std::max( 1, perRow ) ) * 8;
				for ( int t = 0; t < tabCount; ++t ) {
					int r = t / perRow, c = t % perRow;
					glm::ivec4 tb{ w.x + 8 + c * tw, w.y + 8 + ( 2 + r * 2 ) * 16 - 4, tw - 2, 24 };
					if ( lmb == KEYSTATE_RISING && inBox( tb ) ) {
						wi = bringToFront( wi );
						windows[ wi ].activeTab = t;
						return;
					}
				}
			}
			uint32_t nextElemPickId = w.basePickId + 16u;
			for ( size_t ei = 0; ei < w.elements.size(); ++ei ) {
				auto& e = w.elements[ ei ];
				if ( !w.tabs.empty() && e.tab != w.activeTab ) continue;
				const bool isRangeElem = ( e.type == win98ElemType_e::SLIDER_FLOAT || e.type == win98ElemType_e::SLIDER_INT || e.type == win98ElemType_e::PROGRESS );
				uint32_t pid = nextElemPickId;
				uint32_t pSpan = isRangeElem ? 256u : 1u;
				e.pickId = pid;
				e.pickSpan = pSpan;
				nextElemPickId += pSpan;
				if ( e.type == win98ElemType_e::PICK_INSPECTOR && lmb == KEYSTATE_RISING && inBox( e.bounds ) ) {
					float sr = ( e.fVal > 0.05f ) ? e.fVal : 0.55f;
					if ( std::abs( mp.x - ( e.bounds.x + int( float( e.bounds.z ) * sr ) ) ) <= 6 ) {
						wi = bringToFront( wi );
						splitDragWin = wi;
						splitDragElem = e.id;
						return;
					}
				}
				if ( e.type != win98ElemType_e::LABEL && e.type != win98ElemType_e::SEPARATOR && e.type != win98ElemType_e::PICK_INSPECTOR && ( ( lmb == KEYSTATE_RISING && inBox( e.bounds ) ) || ( lmb == KEYSTATE_ON && activePick == int( pid ) ) ) ) {
					if ( lmb == KEYSTATE_RISING ) {
						wi = bringToFront( wi );
						activePick = int( pid );
						focusedInput = ( e.type == win98ElemType_e::TEXT_INPUT ) ? e.id : "";
					}
					if ( ( e.type == win98ElemType_e::BUTTON || e.type == win98ElemType_e::NAV_BUTTON ) && lmb == KEYSTATE_RISING ) {
						if ( e.onClick ) e.onClick();
					} else if ( e.type == win98ElemType_e::CHECKBOX && lmb == KEYSTATE_RISING ) {
						e.bVal = !e.bVal;
					} else if ( e.type == win98ElemType_e::RADIO && lmb == KEYSTATE_RISING ) {
						for ( auto& o : w.elements )
							if ( o.group == e.group ) o.iVal = 0;
						e.iVal = 1;
					} else if ( e.type == win98ElemType_e::DROPDOWN && lmb == KEYSTATE_RISING ) {
						e.open = !e.open;
					} else if ( e.type == win98ElemType_e::SLIDER_FLOAT || e.type == win98ElemType_e::SLIDER_INT ) {
						float u = std::clamp( float( mp.x - e.bounds.x ) / float( std::max( 1, e.bounds.z ) ), 0.0f, 1.0f );
						e.fVal = glm::mix( e.fMin, e.fMax, u );
						if ( e.type == win98ElemType_e::SLIDER_INT ) e.fVal = std::round( e.fVal );
						e.iVal = int( std::round( e.fVal ) );
					}
					return;
				}
			}
			if ( !w.dragTitleOnly && lmb == KEYSTATE_RISING && inBox( { w.x, w.y, w.w, w.h } ) ) {
				wi = bringToFront( wi );
				dragWin = wi;
				dragOff = { mp.x - windows[ wi ].x, mp.y - windows[ wi ].y };
				return;
			}
		}
		if ( !focusedInput.empty() && in.getState4( KEY_TAB ) == KEYSTATE_RISING ) {
			for ( const auto& w : windows ) {
				if ( !w.visible ) continue;
				std::vector< std::string > inputs;
				int curPos = -1;
				for ( const auto& el : w.elements ) {
					if ( el.type != win98ElemType_e::TEXT_INPUT ) continue;
					if ( !w.tabs.empty() && el.tab != w.activeTab ) continue;
					if ( el.id == focusedInput ) curPos = int( inputs.size() );
					inputs.push_back( el.id );
				}
				if ( curPos >= 0 && !inputs.empty() ) {
					const int n = int( inputs.size() );
					const int step = in.shiftHeld() ? -1 : 1;
					focusedInput = inputs[ ( curPos + step + n ) % n ];
					break;
				}
			}
		}
		if ( !focusedInput.empty() ) {
			for ( auto& w : windows )
				for ( auto& e : w.elements )
					if ( e.id == focusedInput ) {
						if ( in.getState4( KEY_ESCAPE ) == KEYSTATE_RISING || in.getState4( KEY_ENTER ) == KEYSTATE_RISING ) {
							focusedInput.clear();
							return;
						}
						if ( in.getState4( KEY_BACKSPACE ) == KEYSTATE_RISING && !e.sVal.empty() ) e.sVal.pop_back();
						if ( in.getState4( KEY_SPACE ) == KEYSTATE_RISING ) e.sVal.push_back( ' ' );
						const char* alpha = " abcdefghijklmnopqrstuvwxyz";
						for ( int k = 1; k <= 26; ++k )
							if ( in.getState4( keyName_t( k ) ) == KEYSTATE_RISING ) e.sVal.push_back( in.shiftHeld() ? char( std::toupper( alpha[ k ] ) ) : alpha[ k ] );
						const char* digits = "0123456789";
						for ( int k = 0; k < 10; ++k ) {
							if ( in.getState4( keyName_t( KEY_0 + k ) ) == KEYSTATE_RISING ) e.sVal.push_back( digits[ k ] );
							if ( in.getState4( keyName_t( KEY_KP_1 + k ) ) == KEYSTATE_RISING ) e.sVal.push_back( ( k < 9 ) ? digits[ k + 1 ] : '0' );
						}
						if ( in.getState4( KEY_PERIOD ) == KEYSTATE_RISING || in.getState4( KEY_KP_PERIOD ) == KEYSTATE_RISING ) e.sVal.push_back( '.' );
						if ( in.getState4( KEY_MINUS ) == KEYSTATE_RISING || in.getState4( KEY_KP_MINUS ) == KEYSTATE_RISING ) e.sVal.push_back( '-' );
					}
		}
	}
	void render( VkCommandBuffer cmd, frameData_t& fd, VkExtent2D ext, uint32_t seed, uint32_t frame, bool consoleOpen ) {
		auto& alloc = fd.descriptors;
		activeSlot = uint32_t( frame % FRAME_OVERLAP );
		struct winSpan_t {
			size_t winIdx;
			uint32_t firstQuad;
			uint32_t quadCount;
		};
		std::vector< winSpan_t > spans;
		quads.clear();
		if ( auto* popLyr = text ? text->getLayer( "win98_popup" ) : nullptr ) popLyr->clear();
		const glm::vec4 face{ 0.753f, 0.753f, 0.753f, 1.0f }, white{ 1.0f }, black{ 0.04f, 0.04f, 0.04f, 1.0f }, navy{ 0.0f, 0.0f, 0.50f, 1.0f };
		constexpr int GW = 8, GH = 16;

		for ( size_t wi = 0; wi < windows.size(); ++wi ) {
			auto& w = windows[ wi ];
			uint32_t spanStart = uint32_t( quads.size() );
			auto* lyr = text ? text->getLayer( "win98_" + w.id ) : nullptr;
			if ( !lyr && text && text->fonts.count( "term" ) ) lyr = &text->addLayer( "win98_" + w.id, "term", { 0, 0 }, 60 );
			if ( lyr ) {
				lyr->clear();
				lyr->visible = w.visible;
				lyr->offsetPx = { w.x + 8, w.y + 8 };
				lyr->clipRectPx = { w.x + 2, w.y + 2, w.x + w.w - 2, w.y + w.h - 2 };
			}
			if ( !w.visible ) continue;
			auto putCell = [ & ]( int col, int row, const std::string& str, glm::ivec3 colRgb ) {
				if ( lyr && col >= 0 && row >= 0 ) lyr->writeString( { uint32_t( col ), uint32_t( row ) }, str, colRgb );
			};
			pushQuad( float( w.x ), float( w.y ), float( w.w ), float( w.h ), face, 3u, w.basePickId );
			w.titleBar = { w.x + 4, w.y + 4, w.w - 8, 24 };
			pushQuad( float( w.titleBar.x ), float( w.titleBar.y ), float( w.titleBar.z ), float( w.titleBar.w ), navy, 4u, w.basePickId + 1u );
			putCell( 0, 0, w.title.substr( 0, size_t( std::max( 4, ( w.w - 36 ) / GW ) ) ), { 255, 255, 255 } );
			if ( w.resizable ) pushQuad( float( w.x + w.w - 15 ), float( w.y + w.h - 15 ), 11.0f, 11.0f, { 0.45f, 0.45f, 0.45f, 1.0f }, 7u, w.basePickId );
			w.closeBtn = { w.x + w.w - 24, w.y + 7, 18, 18 };
			pushQuad( float( w.closeBtn.x ), float( w.closeBtn.y ), 18.0f, 18.0f, face, 1u, w.basePickId + 2u );
			pushQuad( float( w.closeBtn.x + 3 ), float( w.closeBtn.y + 3 ), 12.0f, 12.0f, w.closeable ? black : glm::vec4{ 0.52f, 0.52f, 0.52f, 1.0f }, 6u | ( 7u << 8u ), w.basePickId + 2u );

			int curRow = 2, tabRows = w.tabs.empty() ? 0 : ( w.tabs.size() > 4 ? 2 : 1 );
			if ( tabRows > 0 ) {
				int perRow = ( int( w.tabs.size() ) + tabRows - 1 ) / tabRows;
				int colsPerTab = std::max( 4, ( ( w.w - 16 ) / GW ) / std::max( 1, perRow ) ), tw = colsPerTab * GW;
				for ( int t = 0; t < int( w.tabs.size() ); ++t ) {
					int r = t / perRow, c = t % perRow;
					bool act = ( t == w.activeTab );
					int tabRow = 2 + r * 2, tabTextY = w.y + 8 + tabRow * GH;
					pushQuad( float( w.x + 8 + c * tw ), float( tabTextY - 4 - ( act ? 2 : 0 ) ), float( tw - 2 ), float( 24 + ( act ? 4 : 0 ) ), face, 1u, w.basePickId + 3u + uint32_t( t ) );
					putCell( c * colsPerTab + 1, tabRow, w.tabs[ t ].substr( 0, size_t( std::max( 2, colsPerTab - 2 ) ) ), { 10, 10, 10 } );
				}
				curRow = 2 + tabRows * 2;
				int paneY = w.y + 8 + curRow * GH - 6;
				pushQuad( float( w.x + 8 ), float( paneY ), float( w.w - 16 ), float( w.y + w.h - 8 - paneY ), face, 1u, w.basePickId );
				curRow += 1;
			}

			uint32_t nextElemPickId = w.basePickId + 16u;
			int navCol = 1, openDropRow = 0;
			win98Element_t* openDrop = nullptr;
			uint32_t openDropPick = 0;
			for ( size_t ei = 0; ei < w.elements.size(); ++ei ) {
				auto& e = w.elements[ ei ];
				if ( !w.tabs.empty() && e.tab != w.activeTab ) continue;
				const bool isRangeElem = ( e.type == win98ElemType_e::SLIDER_FLOAT || e.type == win98ElemType_e::SLIDER_INT || e.type == win98ElemType_e::PROGRESS );
				uint32_t pid = nextElemPickId;
				uint32_t pSpan = isRangeElem ? 256u : 1u;
				e.pickId = pid;
				e.pickSpan = pSpan;
				nextElemPickId += pSpan;
				int textY = w.y + 8 + curRow * GH;
				if ( e.type == win98ElemType_e::NAV_BUTTON ) {
					int bx = w.x + 8 + navCol * GW, by = textY - 4;
					e.bounds = { bx, by, 26, 24 };
					pushQuad( float( bx ), float( by ), 26.0f, 24.0f, face, 1u, pid );
					pushQuad( float( bx + 7 ), float( by + 6 ), 12.0f, 12.0f, black, 6u | ( e.spriteId << 8u ), pid );
					navCol += 4;
					if ( ei + 1 >= w.elements.size() || w.elements[ ei + 1 ].type != win98ElemType_e::NAV_BUTTON ) {
						curRow += 2;
						navCol = 1;
					}
					continue;
				}
				int boxX = w.x + 16, boxW = w.w - 32;
				e.bounds = { boxX, textY - 4, boxW, 24 };
				if ( e.type == win98ElemType_e::LABEL ) {
					putCell( 1, curRow, e.label, { 12, 12, 12 } );
					curRow += ( ei + 1 < w.elements.size() && w.elements[ ei + 1 ].type == win98ElemType_e::LABEL ) ? 1 : 2;
				} else if ( e.type == win98ElemType_e::SEPARATOR ) {
					pushQuad( float( boxX ), float( textY + 7 ), float( boxW ), 2.0f, face, 2u, pid );
					curRow += 1;
				} else if ( e.type == win98ElemType_e::BUTTON ) {
					pushQuad( float( boxX ), float( textY - 4 ), float( boxW ), 24.0f, face, 1u, pid );
					putCell( 2, curRow, e.label, { 10, 10, 10 } );
					curRow += 2;
				} else if ( e.type == win98ElemType_e::CHECKBOX ) {
					e.bounds = { boxX, textY, 16, 16 };
					pushQuad( float( boxX ), float( textY ), 16.0f, 16.0f, white, 2u, pid );
					if ( e.bVal ) pushQuad( float( boxX + 2 ), float( textY + 2 ), 12.0f, 12.0f, black, 6u | ( 5u << 8u ), pid );
					putCell( 4, curRow, e.label, { 10, 10, 10 } );
					curRow += 2;
				} else if ( e.type == win98ElemType_e::RADIO ) {
					e.bounds = { boxX, textY, 16, 16 };
					pushQuad( float( boxX ), float( textY ), 16.0f, 16.0f, white, 5u | ( uint32_t( e.iVal > 0 ) << 8u ), pid );
					putCell( 4, curRow, e.label, { 10, 10, 10 } );
					curRow += 2;
				} else if ( e.type == win98ElemType_e::SLIDER_FLOAT || e.type == win98ElemType_e::SLIDER_INT ) {
					putCell( 1, curRow, ( e.type == win98ElemType_e::SLIDER_INT ) ? fmt::format( "{}: {}", e.label, e.iVal ) : fmt::format( "{}: {:.5f}", e.label, e.fVal ), { 10, 10, 10 } );
					int trackY = textY + GH + 2;
					e.bounds = { boxX, trackY, boxW, 18 };
					pushQuad( float( boxX ), float( trackY + 6 ), float( boxW ), 6.0f, face, 2u, pid, 1u, pSpan );
					float u = ( e.fMax > e.fMin ) ? std::clamp( ( e.fVal - e.fMin ) / ( e.fMax - e.fMin ), 0.0f, 1.0f ) : 0.0f;
					pushQuad( float( boxX ) + u * float( boxW - 12 ), float( trackY ), 12.0f, 18.0f, face, 1u, pid, 1u, pSpan );
					curRow += 3;
				} else if ( e.type == win98ElemType_e::TEXT_INPUT ) {
					pushQuad( float( boxX ), float( textY - 4 ), float( boxW ), 24.0f, white, 2u, pid );
					putCell( 2, curRow, e.sVal + ( focusedInput == e.id ? "_" : "" ), { 10, 10, 10 } );
					curRow += 2;
				} else if ( e.type == win98ElemType_e::PROGRESS ) {
					pushQuad( float( boxX ), float( textY - 3 ), float( boxW ), 22.0f, face, 2u, pid, 1u, pSpan );
					float u = std::clamp( e.fVal, 0.0f, 1.0f );
					if ( u > 0.01f ) pushQuad( float( boxX + 2 ), float( textY - 1 ), float( boxW - 4 ) * u, 18.0f, navy, 0u, pid, 1u, pSpan );
					curRow += 2;
				} else if ( e.type == win98ElemType_e::PICK_INSPECTOR ) {
					int bodyTop = textY, bodyH = std::max( 96, ( w.y + w.h - 14 ) - bodyTop );
					e.bounds = { boxX, bodyTop, boxW, bodyH };
					if ( e.fVal <= 0.05f ) e.fVal = 0.55f;
					float sr = std::clamp( e.fVal, 0.20f, 0.80f );
					int canvasX = boxX, canvasW = std::clamp( int( float( boxW ) * sr ) - 3, 48, std::max( 48, boxW - 64 ) );
					int splitX = canvasX + canvasW, listX = splitX + 6, listW = std::max( 48, boxX + boxW - listX );
					pushQuad( float( canvasX ), float( bodyTop ), float( canvasW ), float( bodyH ), { 0.05f, 0.04f, 0.08f, 1.0f }, 2u, pid );
					pushQuad( float( splitX ), float( bodyTop ), 6.0f, float( bodyH ), face, 1u, pid );
					pushQuad( float( listX ), float( bodyTop ), float( listW ), float( bodyH ), { 0.07f, 0.06f, 0.11f, 1.0f }, 2u, pid );
					std::string targetId = "demoTools";
					for ( const auto& el : w.elements )
						if ( el.type == win98ElemType_e::DROPDOWN && el.iVal >= 0 && el.iVal < int( el.options.size() ) ) {
							targetId = el.options[ el.iVal ];
							break;
						}
					const win98Window_t* tw = nullptr;
					for ( const auto& cand : windows )
						if ( cand.id == targetId ) {
							tw = &cand;
							break;
						}
					if ( !tw && !windows.empty() ) tw = &windows.front();
					int listCol0 = std::max( 1, ( listX + 4 - ( w.x + 8 ) + GW - 1 ) / GW );
					int listCols = std::max( 4, ( ( w.x + w.w - 16 ) - ( w.x + 8 + listCol0 * GW ) ) / GW );
					int listRow = curRow, maxRows = std::max( 1, bodyH / GH );
					auto addItem = [ & ]( uint32_t itemPick, const std::string& name, glm::ivec4 srcR, bool hasGrad ) {
						glm::ivec3 rgb = hashPickRgb( itemPick );
						glm::vec4 fcol{ float( rgb.r ) / 255.0f, float( rgb.g ) / 255.0f, float( rgb.b ) / 255.0f, 1.0f };
						if ( tw && tw->w > 0 && tw->h > 0 && srcR.z > 0 && srcR.w > 0 ) {
							int pad = 10;
							float sc = std::min( float( std::max( 8, canvasW - pad * 2 ) ) / float( tw->w ), float( std::max( 8, bodyH - pad * 2 ) ) / float( tw->h ) );
							float ox = float( canvasX ) + ( float( canvasW ) - float( tw->w ) * sc ) * 0.5f, oy = float( bodyTop ) + ( float( bodyH ) - float( tw->h ) * sc ) * 0.5f;
							pushQuad( ox + float( srcR.x - tw->x ) * sc, oy + float( srcR.y - tw->y ) * sc, std::max( 2.0f, float( srcR.z ) * sc ), std::max( 2.0f, float( srcR.w ) * sc ), fcol, hasGrad ? 7u : 0u, pid );
						}
						if ( listRow < curRow + maxRows ) putCell( listCol0, listRow++, name.substr( 0, size_t( listCols ) ), rgb );
					};
					if ( tw ) {
						addItem( tw->basePickId, "Frame: " + tw->id, { tw->x, tw->y, tw->w, tw->h }, false );
						addItem( tw->basePickId + 1u, "Title Bar", tw->titleBar, false );
						addItem( tw->basePickId + 2u, tw->closeable ? "Close [X]" : "Close (Locked)", tw->closeBtn, false );
						int tCnt = int( tw->tabs.size() );
						if ( tCnt > 0 ) {
							int rows = tCnt > 4 ? 2 : 1, perRow = ( tCnt + rows - 1 ) / rows;
							int twPx = std::max( 4, ( ( tw->w - 16 ) / GW ) / std::max( 1, perRow ) ) * GW;
							for ( int t = 0; t < tCnt; ++t ) {
								int r = t / perRow, c = t % perRow;
								addItem( tw->basePickId + 3u + uint32_t( t ), "Tab: " + tw->tabs[ t ], { tw->x + 8 + c * twPx, tw->y + 8 + ( 2 + r * 2 ) * GH - 4, twPx - 2, 24 }, false );
							}
						}
						for ( size_t k = 0; k < tw->elements.size(); ++k ) {
							const auto& tel = tw->elements[ k ];
							if ( !tw->tabs.empty() && tel.tab != tw->activeTab ) continue;
							if ( tel.type == win98ElemType_e::LABEL || tel.type == win98ElemType_e::SEPARATOR ) continue;
							bool isGrad = ( tel.type == win98ElemType_e::SLIDER_FLOAT || tel.type == win98ElemType_e::SLIDER_INT || tel.type == win98ElemType_e::PROGRESS );
							uint32_t elPick = ( tel.pickId != 0u ) ? tel.pickId : ( tw->basePickId + 16u + uint32_t( k ) );
							addItem( elPick, tel.id, tel.bounds, isGrad );
							if ( tel.type == win98ElemType_e::DROPDOWN && tel.open )
								for ( size_t oi = 0; oi < tel.options.size(); ++oi )
									addItem( elPick + 1u + uint32_t( oi ), "  " + tel.options[ oi ], { tel.bounds.x, tel.bounds.y + 20 + int( oi ) * 16, tel.bounds.z, 16 }, false );
						}
					}
					curRow += maxRows;
				} else if ( e.type == win98ElemType_e::DROPDOWN ) {
					pushQuad( float( boxX ), float( textY - 4 ), float( boxW ), 24.0f, white, 2u, pid );
					pushQuad( float( boxX + boxW - 20 ), float( textY - 2 ), 18.0f, 20.0f, face, 1u, pid );
					pushQuad( float( boxX + boxW - 17 ), float( textY + 2 ), 12.0f, 12.0f, black, 6u | ( 6u << 8u ), pid );
					putCell( 2, curRow, ( e.iVal >= 0 && e.iVal < int( e.options.size() ) ) ? e.options[ e.iVal ] : e.label, { 10, 10, 10 } );
					if ( e.open ) {
						openDrop = &e;
						openDropRow = curRow + 1;
						openDropPick = pid;
					}
					curRow += 2;
				}
			}
			if ( w.customDraw ) w.customDraw( *this, lyr );
			if ( openDrop ) {
				auto* popLyr = text ? text->getLayer( "win98_popup" ) : nullptr;
				if ( !popLyr && text && text->fonts.count( "term" ) ) popLyr = &text->addLayer( "win98_popup", "term", { 0, 0 }, 95 );
				if ( popLyr ) {
					popLyr->clear();
					popLyr->visible = true;
					popLyr->offsetPx = { w.x + 8, w.y + 8 };
				}
				int colStart = std::max( 0, ( openDrop->bounds.x - ( w.x + 8 ) ) / GW );
				int colEnd = std::max( colStart + 1, ( openDrop->bounds.x + openDrop->bounds.z - ( w.x + 8 ) + GW - 1 ) / GW );
				for ( size_t oi = 0; oi < openDrop->options.size(); ++oi ) {
					int rowIdx = openDropRow + int( oi ), oy = w.y + 8 + rowIdx * GH;
					bool sel = ( int( oi ) == openDrop->iVal );
					pushQuad( float( openDrop->bounds.x ), float( oy ), float( openDrop->bounds.z ), float( GH ), sel ? navy : white, 0u, openDropPick + 1u + uint32_t( oi ) );
					if ( lyr && rowIdx >= 0 && uint32_t( rowIdx ) < lyr->rows )
						for ( int cx = colStart; cx < colEnd && uint32_t( cx ) < lyr->cols; ++cx )
							lyr->writeCChar( { uint32_t( cx ), uint32_t( rowIdx ) }, cChar_t{} );
					if ( popLyr && rowIdx >= 0 ) popLyr->writeString( { 2u, uint32_t( rowIdx ) }, openDrop->options[ oi ], sel ? glm::ivec3{ 255, 255, 255 } : glm::ivec3{ 10, 10, 10 } );
				}
			}
			spans.push_back( { wi, spanStart, uint32_t( quads.size() ) - spanStart } );
		}
		quadCount = uint32_t( quads.size() );
		if ( !quadCount ) return;
		ensureCapacity( activeSlot, quadCount );
		std::memcpy( quadBuffers[ activeSlot ].info.pMappedData, quads.data(), size_t( quadCount ) * sizeof( win98Quad_t ) );
		auto* p = pipelines->get( "Core_Win98Gui" );
		if ( !p ) return;
		if ( !p->descriptors.empty() ) p->descriptors[ 0 ].size = size_t( quadCount ) * sizeof( win98Quad_t );
		p->pushConstants.param0 = ( ext.width & 0xFFFFu ) | ( ( ext.height & 0xFFFFu ) << 16u );

		std::vector< bool > savedVis;
		if ( text ) {
			savedVis.resize( text->layers.size(), false );
			for ( size_t li = 0; li < text->layers.size(); ++li ) {
				savedVis[ li ] = text->layers[ li ]->visible;
				text->layers[ li ]->visible = false;
			}
		}

		for ( size_t si = 0; si < spans.size(); ++si ) {
			const auto& sp = spans[ si ];
			if ( sp.quadCount > 0 ) {
				p->rasterCfg.dispatch = [ first = sp.firstQuad, n = sp.quadCount ]( VkCommandBuffer c ) { vkCmdDraw( c, 6, n, 0, first ); };
				p->invoke( cmd, vkCtx->device, alloc, seed, frame );
			}
			if ( text ) {
				const bool isViewWin = ( windows[ sp.winIdx ].id == "lensBrowserViewWin" );
				auto* wLyr = text->getLayer( "win98_" + windows[ sp.winIdx ].id );
				auto* tBg = isViewWin ? text->getLayer( "win98_lensTinyBg" ) : nullptr;
				auto* tFg = isViewWin ? text->getLayer( "win98_lensTinyFg" ) : nullptr;
				auto* popLyr = ( si + 1 == spans.size() ) ? text->getLayer( "win98_popup" ) : nullptr;
				if ( wLyr ) wLyr->visible = true;
				if ( tBg ) tBg->visible = true;
				if ( tFg ) tFg->visible = true;
				if ( popLyr ) popLyr->visible = true;
				if ( wLyr || popLyr ) {
					vk::transitionImage( cmd, *drawImage, VK_IMAGE_LAYOUT_GENERAL );
					text->render( cmd, alloc, ext, seed, frame );
				}
				if ( wLyr ) wLyr->visible = false;
				if ( tBg ) tBg->visible = false;
				if ( tFg ) tFg->visible = false;
				if ( popLyr ) popLyr->visible = false;
			}
		}

		if ( text ) {
			for ( size_t li = 0; li < text->layers.size(); ++li ) {
				const std::string& nm = text->layers[ li ]->name;
				text->layers[ li ]->visible = ( nm.rfind( "win98_", 0 ) == 0 ) ? false : savedVis[ li ];
			}
		}
		if ( postRender ) postRender( cmd, fd );
	}
	void shutdown() {
		for ( uint32_t s = 0; s < FRAME_OVERLAP; ++s ) {
			if ( vkCtx && quadBuffers[ s ].buffer ) {
				vkCtx->destroyBuffer( quadBuffers[ s ] );
				quadBuffers[ s ] = {};
			}
		}
		if ( vkCtx && pickStage.buffer ) {
			vkCtx->destroyBuffer( pickStage );
			pickStage = {};
		}
	}
};
#endif
