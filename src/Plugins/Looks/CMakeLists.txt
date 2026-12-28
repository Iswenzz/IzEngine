add_library(Looks SHARED
	Module.cpp)

target_precompile_headers(Looks PRIVATE ../../Engine/Core/Common.hpp)
iz_plugin(Looks)

if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()
