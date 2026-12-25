if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Canvas.hpp
	Canvas.cpp
	Math.hpp
	Math.cpp
	Placement.hpp
	Placement.cpp)
