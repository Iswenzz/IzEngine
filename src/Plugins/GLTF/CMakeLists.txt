add_library(GLTF SHARED
	Builder.hpp
	Builder.cpp
	Document.hpp
	Document.cpp
	Geometry.cpp
	Importer.hpp
	Importer.cpp
	Module.cpp
	Panel.hpp
	Panel.cpp
	Surfaces.cpp)

target_precompile_headers(GLTF PRIVATE ../../Engine/Core/Common.hpp)
iz_plugin(GLTF)

if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()
