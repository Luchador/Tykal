#pragma once

#include <SDL3/SDL_pixels.h>

// Shared sRGB palette for editor surfaces and controls.
namespace editor::theme
{
inline constexpr SDL_Color chrome    { 27,  27,  27, 255};
inline constexpr SDL_Color divider   { 20,  20,  20, 255};
inline constexpr SDL_Color panel     { 42,  42,  42, 255};
inline constexpr SDL_Color properties{ 48,  48,  48, 255};
inline constexpr SDL_Color header    { 54,  54,  54, 255};
inline constexpr SDL_Color viewport  { 64,  64,  64, 255};
inline constexpr SDL_Color text      {232, 232, 232, 255};
inline constexpr SDL_Color muted     {184, 184, 184, 255};
inline constexpr SDL_Color grip      {104, 104, 104, 255};
inline constexpr SDL_Color hover     { 71,  71,  71, 255};
inline constexpr SDL_Color selection { 49,  92, 152, 255};
inline constexpr SDL_Color outline   {255, 177,  32, 255};
inline constexpr SDL_Color accent    {103, 163, 247, 255};
}
