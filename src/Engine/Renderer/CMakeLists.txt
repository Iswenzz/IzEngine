add_subdirectory(2D)
add_subdirectory(Camera)
add_subdirectory(Device)

if(BUILD_SCENE)
	add_subdirectory(3D)
endif()

if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_precompile_headers(IzEngine PRIVATE Common.hpp)

target_sources(IzEngine PRIVATE
	Common.hpp
	Renderer.hpp
	Renderer.cpp)
