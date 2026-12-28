if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Asset.hpp
	Asset.cpp
	AssetFile.hpp
	AssetFile.cpp
	BlockDecoder.hpp
	BlockDecoder.cpp
	DDS.hpp
	DDS.cpp
	Images.hpp
	Images.cpp
	Library.hpp
	Library.cpp
	Panorama.hpp
	Panorama.cpp
	ShaderPart.hpp
	ShaderPart.cpp
	Shapes.hpp
	Shapes.cpp)
