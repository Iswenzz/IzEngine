if(BUILD_TESTING AND BUILD_SCENE)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Command.hpp
	Manager.hpp
	Manager.cpp
	Plugin.hpp
	Plugin.cpp
	Registry.hpp
	Registry.cpp)

if(BUILD_SCENE)
	target_sources(IzEngine PRIVATE
		Common.hpp
		Editor.hpp
		Editor.cpp
		Scene.hpp
		Scene.cpp)
endif()
