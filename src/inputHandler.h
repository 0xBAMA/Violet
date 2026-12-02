// =============================================================================
// inputHandler.h - Unified SDL3 Keyboard & Mouse Input System
//   - Compact 128-bit bitfield packing 106 keyboard and mouse button states
//   - 64-frame ring buffer history for edge detection & temporal smoothing
//   - Instant state(getState) & 4-state edge queries(ON, RISING, FALLING, OFF)
//   - Soft/analog key averaging across frame history(getState_soft)
//   - Per-frame mouse delta(getMouseDelta) & click-drag offset(mouseDragDelta)
//   - Relative/locked cursor mode support via SDL_GetRelativeMouseState
//   - Frame-accumulated mouse scroll wheel tracking(getMouseWheel)
//   - High-resolution frame-to-frame delta timing(millisecondsSinceLastUpdate)
// =============================================================================
#ifndef INPUTHANDLER_H
#define INPUTHANDLER_H

#include <SDL3/SDL.h>
#include <glm/glm.hpp>
#include <chrono>
#include <cstdint>

using glm::ivec2;
using glm::vec2;

enum keyName_t {
	KEY_NONE = 0          , KEY_A = 1             , KEY_B                 , KEY_C,
	KEY_D                 , KEY_E                 , KEY_F                 , KEY_G,
	KEY_H                 , KEY_I                 , KEY_J                 , KEY_K,
	KEY_L                 , KEY_M                 , KEY_N                 , KEY_O,
	KEY_P                 , KEY_Q                 , KEY_R                 , KEY_S,
	KEY_T                 , KEY_U                 , KEY_V                 , KEY_W,
	KEY_X                 , KEY_Y                 , KEY_Z                 , KEY_0,
	KEY_1                 , KEY_2                 , KEY_3                 , KEY_4,
	KEY_5                 , KEY_6                 , KEY_7                 , KEY_8,
	KEY_9                 , KEY_ENTER             , KEY_ESCAPE            , KEY_BACKSPACE,
	KEY_TAB               , KEY_SPACE             , KEY_MINUS             , KEY_EQUALS,
	KEY_LEFT_BRACKET      , KEY_RIGHT_BRACKET     , KEY_BACKSLASH         , KEY_SEMICOLON,
	KEY_APOSTROPHE        , KEY_VERTICAL_BAR      , KEY_GRAVE             , KEY_COMMA,
	KEY_PERIOD            , KEY_SLASH             , KEY_HOME              , KEY_END,
	KEY_PAGEUP            , KEY_PAGEDOWN          , KEY_DELETE            , KEY_UP,
	KEY_DOWN              , KEY_LEFT              , KEY_RIGHT             , KEY_KP_DIVIDE,
	KEY_KP_MULTIPLY       , KEY_KP_MINUS          , KEY_KP_PLUS           , KEY_KP_ENTER,
	KEY_KP_1              , KEY_KP_2              , KEY_KP_3              , KEY_KP_4,
	KEY_KP_5              , KEY_KP_6              , KEY_KP_7              , KEY_KP_8,
	KEY_KP_9              , KEY_KP_0              , KEY_KP_PERIOD         , KEY_KP_EQUALS,
	KEY_KP_COMMA          , KEY_F1                , KEY_F2                , KEY_F3,
	KEY_F4                , KEY_F5                , KEY_F6                , KEY_F7,
	KEY_F8                , KEY_F9                , KEY_F10               , KEY_F11,
	KEY_F12               , KEY_LEFT_CTRL         , KEY_LEFT_SHIFT        , KEY_LEFT_ALT,
	KEY_LEFT_SUPER        , KEY_RIGHT_CTRL        , KEY_RIGHT_SHIFT       , KEY_RIGHT_ALT,
	KEY_RIGHT_SUPER       , MOUSE_BUTTON_LEFT     , MOUSE_BUTTON_MIDDLE   , MOUSE_BUTTON_RIGHT,
	MOUSE_BUTTON_X1       , MOUSE_BUTTON_X2       , NUM_INPUTS
};

struct keyboardState_t {
	std::chrono::time_point<std::chrono::system_clock> timestamp;
	ivec2 mousePosition           = ivec2( 0 );
	vec2 mousePositionNormalized = vec2( 0.0f );
	vec2 mouseDelta              = vec2( 0.0f );
	vec2 mouseWheel              = vec2( 0.0f );
	uint32_t data[ 4 ]             = { 0 };

	// bitfield management utilities
	void reset() { data[ 0 ] = data[ 1 ] = data[ 2 ] = data[ 3 ] = 0; mouseWheel = vec2( 0.0f ); }
	ivec2 getLocation( keyName_t k ) const { return ivec2( int( k ) / 32, int( k ) % 32 ); }
	void setState( keyName_t k ) { ivec2 l = getLocation( k ); data[ l.x ] |= ( 1u << l.y ); }
	bool getState( keyName_t k ) const { ivec2 l = getLocation( k ); return ( data[ l.x ] >> l.y ) & 1u; }
	bool alphasActive() const { return ( data[ 0 ] & 0b0000'0111'1111'1111'1111'1111'1111'1110 ) != 0; }
};

constexpr int KEYSTATE_ON = 0, KEYSTATE_OFF = 1, KEYSTATE_RISING = 2, KEYSTATE_FALLING = 3;

struct keyMapEntry_t { SDL_Scancode scancode; keyName_t key; };
constexpr keyMapEntry_t KEY_MAP[] = {
	{ SDL_SCANCODE_A              , KEY_A              }, { SDL_SCANCODE_B              , KEY_B              },
	{ SDL_SCANCODE_C              , KEY_C              }, { SDL_SCANCODE_D              , KEY_D              },
	{ SDL_SCANCODE_E              , KEY_E              }, { SDL_SCANCODE_F              , KEY_F              },
	{ SDL_SCANCODE_G              , KEY_G              }, { SDL_SCANCODE_H              , KEY_H              },
	{ SDL_SCANCODE_I              , KEY_I              }, { SDL_SCANCODE_J              , KEY_J              },
	{ SDL_SCANCODE_K              , KEY_K              }, { SDL_SCANCODE_L              , KEY_L              },
	{ SDL_SCANCODE_M              , KEY_M              }, { SDL_SCANCODE_N              , KEY_N              },
	{ SDL_SCANCODE_O              , KEY_O              }, { SDL_SCANCODE_P              , KEY_P              },
	{ SDL_SCANCODE_Q              , KEY_Q              }, { SDL_SCANCODE_R              , KEY_R              },
	{ SDL_SCANCODE_S              , KEY_S              }, { SDL_SCANCODE_T              , KEY_T              },
	{ SDL_SCANCODE_U              , KEY_U              }, { SDL_SCANCODE_V              , KEY_V              },
	{ SDL_SCANCODE_W              , KEY_W              }, { SDL_SCANCODE_X              , KEY_X              },
	{ SDL_SCANCODE_Y              , KEY_Y              }, { SDL_SCANCODE_Z              , KEY_Z              },
	{ SDL_SCANCODE_0              , KEY_0              }, { SDL_SCANCODE_1              , KEY_1              },
	{ SDL_SCANCODE_2              , KEY_2              }, { SDL_SCANCODE_3              , KEY_3              },
	{ SDL_SCANCODE_4              , KEY_4              }, { SDL_SCANCODE_5              , KEY_5              },
	{ SDL_SCANCODE_6              , KEY_6              }, { SDL_SCANCODE_7              , KEY_7              },
	{ SDL_SCANCODE_8              , KEY_8              }, { SDL_SCANCODE_9              , KEY_9              },
	{ SDL_SCANCODE_RETURN         , KEY_ENTER          }, { SDL_SCANCODE_ESCAPE         , KEY_ESCAPE         },
	{ SDL_SCANCODE_BACKSPACE      , KEY_BACKSPACE      }, { SDL_SCANCODE_TAB            , KEY_TAB            },
	{ SDL_SCANCODE_SPACE          , KEY_SPACE          }, { SDL_SCANCODE_MINUS          , KEY_MINUS          },
	{ SDL_SCANCODE_EQUALS         , KEY_EQUALS         }, { SDL_SCANCODE_LEFTBRACKET    , KEY_LEFT_BRACKET   },
	{ SDL_SCANCODE_RIGHTBRACKET   , KEY_RIGHT_BRACKET  }, { SDL_SCANCODE_BACKSLASH      , KEY_BACKSLASH      },
	{ SDL_SCANCODE_SEMICOLON      , KEY_SEMICOLON      }, { SDL_SCANCODE_APOSTROPHE     , KEY_APOSTROPHE     },
	{ SDL_SCANCODE_NONUSBACKSLASH , KEY_VERTICAL_BAR   }, { SDL_SCANCODE_GRAVE          , KEY_GRAVE          },
	{ SDL_SCANCODE_COMMA          , KEY_COMMA          }, { SDL_SCANCODE_PERIOD         , KEY_PERIOD         },
	{ SDL_SCANCODE_SLASH          , KEY_SLASH          }, { SDL_SCANCODE_HOME           , KEY_HOME           },
	{ SDL_SCANCODE_END            , KEY_END            }, { SDL_SCANCODE_PAGEUP         , KEY_PAGEUP         },
	{ SDL_SCANCODE_PAGEDOWN       , KEY_PAGEDOWN       }, { SDL_SCANCODE_DELETE         , KEY_DELETE         },
	{ SDL_SCANCODE_UP             , KEY_UP             }, { SDL_SCANCODE_DOWN           , KEY_DOWN           },
	{ SDL_SCANCODE_LEFT           , KEY_LEFT           }, { SDL_SCANCODE_RIGHT          , KEY_RIGHT          },
	{ SDL_SCANCODE_KP_DIVIDE      , KEY_KP_DIVIDE      }, { SDL_SCANCODE_KP_MULTIPLY    , KEY_KP_MULTIPLY    },
	{ SDL_SCANCODE_KP_MINUS       , KEY_KP_MINUS       }, { SDL_SCANCODE_KP_PLUS        , KEY_KP_PLUS        },
	{ SDL_SCANCODE_KP_ENTER       , KEY_KP_ENTER       }, { SDL_SCANCODE_KP_PERIOD      , KEY_KP_PERIOD      },
	{ SDL_SCANCODE_KP_EQUALS      , KEY_KP_EQUALS      }, { SDL_SCANCODE_KP_COMMA       , KEY_KP_COMMA       },
	{ SDL_SCANCODE_KP_1           , KEY_KP_1           }, { SDL_SCANCODE_KP_2           , KEY_KP_2           },
	{ SDL_SCANCODE_KP_3           , KEY_KP_3           }, { SDL_SCANCODE_KP_4           , KEY_KP_4           },
	{ SDL_SCANCODE_KP_5           , KEY_KP_5           }, { SDL_SCANCODE_KP_6           , KEY_KP_6           },
	{ SDL_SCANCODE_KP_7           , KEY_KP_7           }, { SDL_SCANCODE_KP_8           , KEY_KP_8           },
	{ SDL_SCANCODE_KP_9           , KEY_KP_9           }, { SDL_SCANCODE_KP_0           , KEY_KP_0           },
	{ SDL_SCANCODE_F1             , KEY_F1             }, { SDL_SCANCODE_F2             , KEY_F2             },
	{ SDL_SCANCODE_F3             , KEY_F3             }, { SDL_SCANCODE_F4             , KEY_F4             },
	{ SDL_SCANCODE_F5             , KEY_F5             }, { SDL_SCANCODE_F6             , KEY_F6             },
	{ SDL_SCANCODE_F7             , KEY_F7             }, { SDL_SCANCODE_F8             , KEY_F8             },
	{ SDL_SCANCODE_F9             , KEY_F9             }, { SDL_SCANCODE_F10            , KEY_F10            },
	{ SDL_SCANCODE_F11            , KEY_F11            }, { SDL_SCANCODE_F12            , KEY_F12            },
	{ SDL_SCANCODE_LCTRL          , KEY_LEFT_CTRL      }, { SDL_SCANCODE_LSHIFT         , KEY_LEFT_SHIFT     },
	{ SDL_SCANCODE_LALT           , KEY_LEFT_ALT       }, { SDL_SCANCODE_LGUI           , KEY_LEFT_SUPER     },
	{ SDL_SCANCODE_RCTRL          , KEY_RIGHT_CTRL     }, { SDL_SCANCODE_RSHIFT         , KEY_RIGHT_SHIFT    },
	{ SDL_SCANCODE_RALT           , KEY_RIGHT_ALT      }, { SDL_SCANCODE_RGUI           , KEY_RIGHT_SUPER    }
};

struct inputHandler_t {
	SDL_Window* window = nullptr;
	static constexpr int numStateBuffers = 64;
	keyboardState_t stateBuffer[ numStateBuffers ];
	int currentOffset = 0;
	bool dragging = false, relativeMode = false;
	ivec2 clickPush = ivec2( 0 );
	vec2 pendingWheel = vec2( 0.0f );

	void incrementBufferIdx() { currentOffset = ( currentOffset + 1 ) % numStateBuffers; }
	int32_t getBufferOffsetFromCurrent( int offset ) const {
		offset = currentOffset + offset;
		while ( offset < 0 ) offset += numStateBuffers;
		return offset % numStateBuffers;
	}

	void processEvent( const SDL_Event& event ) {
		if ( event.type == SDL_EVENT_MOUSE_WHEEL ) {
			pendingWheel += vec2( event.wheel.x, event.wheel.y );
		}
	}

	void setRelativeMouseMode( bool enabled ) {
		relativeMode = enabled;
		if ( window ) SDL_SetWindowRelativeMouseMode( window, enabled );
	}

	void update() {
		const ivec2 prevPos = stateBuffer[ currentOffset ].mousePosition;
		incrementBufferIdx();
		auto& cur = stateBuffer[ currentOffset ];
		cur.reset();
		cur.mouseWheel = pendingWheel;
		pendingWheel = vec2( 0.0f );

		const bool* state = SDL_GetKeyboardState( nullptr );
		for ( const auto& entry : KEY_MAP ) {
			if ( state[ entry.scancode ] ) cur.setState( entry.key );
		}

		vec2 mouseLoc( 0.0f ), relLoc( 0.0f );
		SDL_MouseButtonFlags mouseState = SDL_GetMouseState( &mouseLoc.x, &mouseLoc.y );
		SDL_GetRelativeMouseState( &relLoc.x, &relLoc.y );
		cur.mousePosition = ivec2( mouseLoc );
		cur.mouseDelta = relativeMode ? relLoc : vec2( cur.mousePosition - prevPos );

		int w = 0, h = 0;
		SDL_GetWindowSize( window, &w, &h );
		if ( w > 0 && h > 0 ) cur.mousePositionNormalized = mouseLoc / vec2( float( w ), float( h ) );

		if ( mouseState & SDL_BUTTON_LMASK )  cur.setState( MOUSE_BUTTON_LEFT );
		if ( mouseState & SDL_BUTTON_MMASK )  cur.setState( MOUSE_BUTTON_MIDDLE );
		if ( mouseState & SDL_BUTTON_RMASK )  cur.setState( MOUSE_BUTTON_RIGHT );
		if ( mouseState & SDL_BUTTON_X1MASK ) cur.setState( MOUSE_BUTTON_X1 );
		if ( mouseState & SDL_BUTTON_X2MASK ) cur.setState( MOUSE_BUTTON_X2 );

		if ( getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_RISING ) { clickPush = cur.mousePosition; dragging = true; }
		else if ( getState4( MOUSE_BUTTON_LEFT ) == KEYSTATE_FALLING ) { dragging = false; }
		cur.timestamp = std::chrono::system_clock::now();
	}

	ivec2 mouseDragDelta() const { return dragging ? ( stateBuffer[ currentOffset ].mousePosition - clickPush ) : ivec2( 0 ); }
	ivec2 getMousePos() const { return stateBuffer[ currentOffset ].mousePosition; }
	vec2 getMousePosNormalized() const { return stateBuffer[ currentOffset ].mousePositionNormalized; }
	vec2 getMouseDelta() const { return stateBuffer[ currentOffset ].mouseDelta; }
	vec2 getMouseWheel() const { return stateBuffer[ currentOffset ].mouseWheel; }
	bool getState( keyName_t k ) const { return stateBuffer[ currentOffset ].getState( k ); }
	bool shiftHeld() const { return getState( KEY_LEFT_SHIFT ) || getState( KEY_RIGHT_SHIFT ); }

	int getState4( keyName_t k ) const {
		bool prev = stateBuffer[ getBufferOffsetFromCurrent( -1 ) ].getState( k );
		bool cur  = stateBuffer[ currentOffset ].getState( k );
		if ( prev && cur ) return KEYSTATE_ON;
		if ( !prev && cur ) return KEYSTATE_RISING;
		if ( prev && !cur ) return KEYSTATE_FALLING;
		return KEYSTATE_OFF;
	}

	float getState_soft( keyName_t k ) const {
		float avg = 0.0f;
		for ( int i = 0; i < numStateBuffers; i++ ) avg += stateBuffer[ getBufferOffsetFromCurrent( -i ) ].getState( k ) ? 1.0f : 0.0f;
		return avg / float( numStateBuffers );
	}

	float millisecondsSinceLastUpdate() const {
		auto t0 = stateBuffer[ getBufferOffsetFromCurrent( -1 ) ].timestamp;
		auto t1 = stateBuffer[ currentOffset ].timestamp;
		return std::chrono::duration_cast<std::chrono::microseconds> ( t1 - t0 ).count() / 1000.0f;
	}
};
#endif
