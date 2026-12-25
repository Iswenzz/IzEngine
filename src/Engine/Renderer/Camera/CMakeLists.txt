if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Camera.hpp
	Camera.cpp
	CameraController.hpp
	CameraController.cpp)
