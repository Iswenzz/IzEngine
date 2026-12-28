// OGG is read by stb_vorbis, whose declarations miniaudio wants before its own code.
#pragma warning(push, 0)
#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

#define MINIAUDIO_IMPLEMENTATION
#include "Library.hpp"

#undef STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>
#pragma warning(pop)
