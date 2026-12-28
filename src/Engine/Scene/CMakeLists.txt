if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Component.hpp
	Component.cpp
	History.hpp
	History.cpp
	Package.hpp
	Package.cpp
	Scene.hpp
	Scene.cpp
	SceneFile.cpp)
