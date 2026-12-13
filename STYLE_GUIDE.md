# Violet C++ & Shader Style Guide

## 1. Indentation, Braces & Alignment
* **Tabs:** Use real tabs (`\t`, width 4) for all indentation; use spaces only for intra-line column alignment.
* **Attached Braces (K&R):** Opening `{`h attaches to the same line after a single space; closing `}` sits on its own line.
* **Vertical Alignment:** Align `=` vertically across consecutive variable declarations or assignments within the same logical block.

```cpp
const int width         = 800;
const int height        = 600;
const float aspectRatio = float( width ) / float( height );
```

## 2. Parentheses, Brackets & Spacing
* **Functions & Methods:** No space before `(`; single space inside non-empty `( ... )`; tight `()` when empty.
* **Control Flow:** Single space before `(` for `if`, `for`, `while`, `switch`, `catch`, and `return ( ... )`.
* **Arrays & Subscripts:** Single space inside brackets (`data[ 0 ]`, `buffer[ i ]`).
* **Commas & Semicolons:** No space before, single space after commas (`func( a, b )`); no space before `;`.

```cpp
void update() {
	if ( isReady() ) {
		processItem( items[ 0 ], count );
	}
}
```

## 3. Types, Pointers & Declarations
* **Pointers & References:** Attach `*`h and `&` to the type (`int* ptr`, `const Mesh& mesh`).
* **Naming:** `camelCase` for functions, methods, and variables; `camelCase_t` for structs/enums; `UPPER_SNAKE_CASE` for enum values and macros.
* **Descriptive Identifiers:** Avoid unnecessarily shortened or cryptic two-letter variable names (such as `ap`, `as`, `ac`, `nd`). Every variable name must be human-readable and clearly indicate its role (e.g., `apertureRadius`, `copyPipe`, `sweepPipe`, `presentPipe`). Single-letter counters (`i`, `j`, `x`, `y`) are allowed only in tight local loops or math coordinates.
* **Initializers:** Use brace initialization `{ ... }` for structs/arrays and `=` for scalar/single-value initialization.

## 4. Control Flow & Switches
* **Braces:** Always use `{ ... }` for multi-line blocks; single line early exits/assignments may omit braces when aligned in a lookup table.
* **Switch Statements:** Indent `case` labels one tab inside `switch`; wrap multi-statement cases in `{ ... }`.

```cpp
switch ( state ) {
	case KEYSTATE_RISING: {
		onPress();
		break;
	}
	case KEYSTATE_FALLING: {
		olRelease();
		break;
	}
	default: break;
}
```

## 5. Classes, Structs & Lambdas
* **Structs vs. Classes:** Prefer `struct` with public data and methods for engine subsystems (`inputHandler_t`, `pipeline_t`); use `private:` only when invariants must be protected.
* **Lambdas:** No space between capture `[...]` and `(`, bracket spacing inside `[ ... ]`, single space inside non-empty `( ... )`, space before `{`.

```cpp
auto isPressed = [ &input ]( keyName_t key ) -> bool {
	return input.getState4( key ) == KEYSTATE_RISING;
};
```

## 6. Templates & Headers
* **Templates:** No space after `template`; single space inside `< ... >` (`template< typename T >`).
* **Header Guards:** Use traditional `#ifndef FILENAME_H`/`#define FILENAME_H`/`#endif` with a brief feature summary header at the top of each file.

```cpp
// =============================================================================
// pipeline.h - Vulkan Compute & Graphics Pipeline Abstraction
//   - blah blah blah description
// 	 - blah blah blah interface or expected usage
//	 - blah blah features
// =============================================================================
#ifndef PIPELINE_H
#define PIPELINE_H

template< typename T >
struct pipelineResource_t {
	T handle;
};

#endif
```