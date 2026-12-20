// =============================================================================
// inputHandler.h - Unified SDL3 Keyboard & Mouse Input System
// =============================================================================
#ifndef INPUTHANDLER_H
#define INPUTHANDLER_H

#include <SDL3/SDL.h>
#include <chrono>
#include <cstdint>
#include <glm/glm.hpp>

using glm::ivec2;
using glm::vec2;

// clang-format off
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
// clang-format on

struct keyboardState_t {
	std::chrono::time_point< std::chrono::system_clock > timestamp;
	ivec2 mousePosition = ivec2( 0 );
	vec2 mousePositionNormalized = vec2( 0.0f );
	vec2 mouseDelta = vec2( 0.0f );
	vec2 mouseWheel = vec2( 0.0f );
	uint32_t data[ 4 ] = { 0 };

	void reset() {
		data[ 0 ] = data[ 1 ] = data[ 2 ] = data[ 3 ] = 0;
		mouseWheel = vec2( 0.0f );
	}

	ivec2 getLocation( keyName_t k ) const { return ( ivec2( int( k ) / 32, int( k ) % 32 ) ); }
	void setState( keyName_t k ) {
		ivec2 l = getLocation( k );
		data[ l.x ] |= ( 1u << l.y );
	}
	bool getState( keyName_t k ) const {
		ivec2 l = getLocation( k );
		return ( ( data[ l.x ] >> l.y ) & 1u );
	}
	bool alphasActive() const { return ( ( data[ 0 ] & 0b0000'0111'1111'1111'1111'1111'1111'1110 ) != 0 ); }
};

constexpr int KEYSTATE_ON = 0, KEYSTATE_OFF = 1, KEYSTATE_RISING = 2, KEYSTATE_FALLING = 3;

// clang-format off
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
// clang-format on

struct inputHandler_t {
	static constexpr int BUFFER_SIZE = 64;
	keyboardState_t stateBuffer[ BUFFER_SIZE ];
	int currentOffset = 0;
	SDL_Window* window = nullptr;
	float coordScale = 1.0f;
	vec2 pendingWheel = vec2( 0.0f );
	ivec2 dragStartPos = ivec2( 0 );
	bool isDragging = false;

	int getBufferOffsetFromCurrent( int offset ) const {
		int idx = ( currentOffset + offset ) % BUFFER_SIZE;
		return ( idx < 0 ? idx + BUFFER_SIZE : idx );
	}

	void processEvent( const SDL_Event& e ) {
		if ( e.type == SDL_EVENT_MOUSE_WHEEL ) {
			pendingWheel.x += e.wheel.x;
			pendingWheel.y += e.wheel.y;
		}
	}

	void update() {
		const int prevOffset = currentOffset;
		currentOffset = getBufferOffsetFromCurrent( 1 );
		keyboardState_t& cur = stateBuffer[ currentOffset ];
		const keyboardState_t& prev = stateBuffer[ prevOffset ];
		cur.reset();
		cur.timestamp = std::chrono::system_clock::now();

		int numKeys = 0;
		const bool* keyStates = SDL_GetKeyboardState( &numKeys );
		for ( const auto& entry : KEY_MAP ) {
			if ( entry.scancode < numKeys && keyStates[ entry.scancode ] ) cur.setState( entry.key );
		}

		float mx = 0.0f, my = 0.0f;
		SDL_MouseButtonFlags btns = SDL_GetMouseState( &mx, &my );
		if ( btns & SDL_BUTTON_LMASK ) cur.setState( MOUSE_BUTTON_LEFT );
		if ( btns & SDL_BUTTON_MMASK ) cur.setState( MOUSE_BUTTON_MIDDLE );
		if ( btns & SDL_BUTTON_RMASK ) cur.setState( MOUSE_BUTTON_RIGHT );
		if ( btns & SDL_BUTTON_X1MASK ) cur.setState( MOUSE_BUTTON_X1 );
		if ( btns & SDL_BUTTON_X2MASK ) cur.setState( MOUSE_BUTTON_X2 );

		cur.mousePosition = ivec2( int( std::round( mx * coordScale ) ), int( std::round( my * coordScale ) ) );
		if ( window ) {
			int w = 1, h = 1;
			SDL_GetWindowSize( window, &w, &h );
			cur.mousePositionNormalized = vec2( mx / float( std::max( 1, w ) ), my / float( std::max( 1, h ) ) );
		}
		if ( window && SDL_GetWindowRelativeMouseMode( window ) ) {
			SDL_GetRelativeMouseState( &cur.mouseDelta.x, &cur.mouseDelta.y );
		} else {
			cur.mouseDelta = vec2( cur.mousePosition - prev.mousePosition );
		}
		cur.mouseWheel = pendingWheel;
		pendingWheel = vec2( 0.0f );
	}

	bool getState( keyName_t k ) const { return ( stateBuffer[ currentOffset ].getState( k ) ); }

	int getState4( keyName_t k ) const {
		const bool cur = stateBuffer[ currentOffset ].getState( k );
		const bool prev = stateBuffer[ getBufferOffsetFromCurrent( -1 ) ].getState( k );
		if ( cur && prev ) return ( KEYSTATE_ON );
		if ( cur && !prev ) return ( KEYSTATE_RISING );
		if ( !cur && prev ) return ( KEYSTATE_FALLING );
		return ( KEYSTATE_OFF );
	}

	bool shiftHeld() const { return ( getState( KEY_LEFT_SHIFT ) || getState( KEY_RIGHT_SHIFT ) ); }
	bool ctrlHeld() const { return ( getState( KEY_LEFT_CTRL ) || getState( KEY_RIGHT_CTRL ) ); }
	bool altHeld() const { return ( getState( KEY_LEFT_ALT ) || getState( KEY_RIGHT_ALT ) ); }
	vec2 getMouseDelta() const { return ( stateBuffer[ currentOffset ].mouseDelta ); }
	vec2 getMouseWheel() const { return ( stateBuffer[ currentOffset ].mouseWheel ); }
	ivec2 getMousePos() const { return ( stateBuffer[ currentOffset ].mousePosition ); }
	vec2 getNormalizedMousePos() const { return ( stateBuffer[ currentOffset ].mousePositionNormalized ); }

	float millisecondsSinceLastUpdate() const {
		auto t0 = stateBuffer[ getBufferOffsetFromCurrent( -1 ) ].timestamp;
		auto t1 = stateBuffer[ currentOffset ].timestamp;
		return ( std::chrono::duration_cast< std::chrono::microseconds >( t1 - t0 ).count() / 1000.0f );
	}
};

#endif
