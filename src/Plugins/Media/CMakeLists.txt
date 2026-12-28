add_library(Media SHARED
	Importers.hpp
	Importers.cpp
	Module.cpp)

target_precompile_headers(Media PRIVATE ../../Engine/Core/Common.hpp)
iz_plugin(Media)

if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()
