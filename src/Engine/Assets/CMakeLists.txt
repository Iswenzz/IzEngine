if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Asset.hpp
	Asset.cpp
	BlockDecoder.hpp
	BlockDecoder.cpp
	DDS.hpp
	DDS.cpp
	Images.hpp
	Images.cpp
	Library.hpp
	Library.cpp
	Shapes.hpp
	Shapes.cpp)
