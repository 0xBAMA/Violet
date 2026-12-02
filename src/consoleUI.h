// =============================================================================
// consoleUI.h - Cross-Platform Monospace Text UI & Layout Builders
//   - Pure string builders decoupled from stdout for reuse in runtime console
//   - Glyph-aware width measurement (safe for UTF-8 box-drawing & ANSI codes)
//   - Reusable rules, key-value rows, progress bars, and CP437-ready frames
// =============================================================================
#ifndef CONSOLEUI_H
#define CONSOLEUI_H

#include <fmt/core.h>
#include <string>
#include <string_view>
#include <algorithm>
#include <cstdint>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace cui {

constexpr std::string_view RESET    = "\x1b[0m";
constexpr std::string_view VIOLET   = "\x1b[38;5;141m";
constexpr std::string_view DIM_GRAY = "\x1b[38;5;240m";
constexpr std::string_view MID_GRAY = "\x1b[38;5;245m";
constexpr std::string_view LIGHT    = "\x1b[38;5;250m";

constexpr std::string_view H_LINE   = "\xE2\x94\x80"; // ─
constexpr std::string_view D_H_LINE = "\xE2\x95\x90"; // ═
constexpr std::string_view D_V_LINE = "\xE2\x95\x91"; // ║
constexpr std::string_view D_TL     = "\xE2\x95\x94"; // ╔
constexpr std::string_view D_TR     = "\xE2\x95\x97"; // ╗
constexpr std::string_view D_BL     = "\xE2\x95\x9A"; // ╚
constexpr std::string_view D_BR     = "\xE2\x95\x9D"; // ╝
constexpr std::string_view FULL_BLK = "\xE2\x96\x88"; // █
constexpr std::string_view SHADE_LT = "\xE2\x96\x91"; // ░

inline void initConsole() {
#ifdef _WIN32
SetConsoleOutputCP( CP_UTF8 );
HANDLE hOut  = GetStdHandle( STD_OUTPUT_HANDLE );
DWORD dwMode = 0;
if ( hOut != INVALID_HANDLE_VALUE && GetConsoleMode( hOut, &dwMode ) ) {
SetConsoleMode( hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING );
}
#endif
}

inline uint32_t glyphCount( std::string_view s ) {
uint32_t count = 0;
for ( unsigned char c : s ) {
if ( ( c & 0xC0 ) != 0x80 ) ++count;
}
return ( count );
}

inline std::string repeatGlyph( std::string_view glyph, uint32_t count ) {
std::string out;
out.reserve( glyph.size() * count );
for ( uint32_t i = 0; i < count; ++i ) out.append( glyph );
return ( out );
}

inline std::string buildRule( uint32_t width = 64, std::string_view color = DIM_GRAY, uint32_t indent = 2 ) {
return ( fmt::format( "{}{}{}{}", std::string( indent, ' ' ), color, repeatGlyph( H_LINE, width ), RESET ) );
}

inline std::string buildField( std::string_view key, std::string_view val, uint32_t keyWidth = 13, uint32_t indent = 2 ) {
return ( fmt::format( "{}{:<{}} : {}", std::string( indent, ' ' ), key, keyWidth, val ) );
}

inline std::string buildBar( float ratio, uint32_t width = 16 ) {
const float clamped   = std::clamp( ratio, 0.0f, 1.0f );
const uint32_t filled = uint32_t( clamped * float( width ) + 0.5f );
return ( fmt::format( "{}{}{}{}{}", VIOLET, repeatGlyph( FULL_BLK, filled ), DIM_GRAY, repeatGlyph( SHADE_LT, width - filled ), RESET ) );
}

inline std::string buildVioletBanner( std::string_view subtitle = "Vulkan 1.3", uint32_t innerWidth = 62 ) {
const std::string_view art[ 6 ] = {
"  \xE2\x96\x88\xE2\x96\x88\xE2\x95\x97   \xE2\x96\x88\xE2\x96\x88\xE2\x95\x97\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97 \xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97 \xE2\x96\x88\xE2\x96\x88\xE2\x95\x97     \xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97",
"  \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91   \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91     \xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D\xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D",
"  \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91   \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91   \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91     \xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97     \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91",
"  \xE2\x95\x9A\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97 \xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x9D\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91   \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x96\x88\xE2\x96\x88\xE2\x95\x91     \xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D     \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91",
"   \xE2\x95\x9A\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x9D \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91\xE2\x95\x9A\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x94\xE2\x95\x9D\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x96\x88\xE2\x95\x97   \xE2\x96\x88\xE2\x96\x88\xE2\x95\x91",
"    \xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D  \xE2\x95\x9A\xE2\x95\x90\xE2\x95\x9D \xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D \xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D\xE2\x95\x9A\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x90\xE2\x95\x9D   \xE2\x95\x9A\xE2\x95\x90\xE2\x95\x9D"
};

const std::string top = repeatGlyph( D_H_LINE, innerWidth );
std::string out = fmt::format( "{}{}{}{}\n", VIOLET, D_TL, top, D_TR );

for ( uint32_t i = 0; i < 6; ++i ) {
const uint32_t cols = glyphCount( art[ i ] );
if ( i == 5 && !subtitle.empty() ) {
const uint32_t subCols  = glyphCount( subtitle );
const uint32_t rightPad = 2;
const uint32_t midPad   = ( innerWidth > cols + subCols + rightPad ) ? ( innerWidth - cols - subCols - rightPad ) : 1;
out += fmt::format( "{}{}{}{}{}{}{}{}{}\n", VIOLET, D_V_LINE, art[ i ], std::string( midPad, ' ' ), LIGHT, subtitle, std::string( rightPad, ' ' ), VIOLET, D_V_LINE );
} else {
const uint32_t pad = ( innerWidth > cols ) ? ( innerWidth - cols ) : 0;
out += fmt::format( "{}{}{}{}{}\n", VIOLET, D_V_LINE, art[ i ], std::string( pad, ' ' ), D_V_LINE );
}
}

out += fmt::format( "{}{}{}{}{}\n", VIOLET, D_BL, top, D_BR, RESET );
return ( out );
}

} // namespace cui
#endif