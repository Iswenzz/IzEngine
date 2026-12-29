if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Bind.hpp
	Bind.cpp
	Gamepad.hpp
	Gamepad.cpp
	Input.hpp
	Input.cpp
	Keyboard.hpp
	Mouse.hpp)
