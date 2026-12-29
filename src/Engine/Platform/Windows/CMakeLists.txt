target_precompile_headers(IzEngine PRIVATE
	Base.hpp)

target_sources(IzEngine PRIVATE
	Base.hpp
	Channel.cpp
	CodeWriter.cpp
	Console.cpp
	Dialog.cpp
	DynamicLibrary.cpp
	Environment.cpp
	Fonts.cpp
	Gamepad.cpp
	Images.cpp
	Input.cpp
	Keyboard.cpp
	Memory.cpp
	Mouse.cpp
	Process.cpp
	Shaders.cpp
	Signature.cpp
	System.cpp
	UI.cpp
	Unicode.hpp
	Unicode.cpp
	Window.cpp)

target_link_libraries(IzEngine PUBLIC d3dcompiler gdi32 ole32 windowscodecs)

if(BUILD_CRASH)
	target_sources(IzEngine PRIVATE Crash.cpp)
endif()
