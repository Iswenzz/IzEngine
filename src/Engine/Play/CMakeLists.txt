if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Behaviour.hpp
	Behaviour.cpp
	Bodies.hpp
	Bodies.cpp
	Characters.hpp
	Characters.cpp
	Controls.hpp
	Controls.cpp
	Game.hpp
	Game.cpp
	GameCode.hpp
	Movement.hpp
	Movement.cpp
	Prefabs.hpp
	Prefabs.cpp
	ShapeStore.hpp
	ShapeStore.cpp
	Sounds.hpp
	Sounds.cpp)
