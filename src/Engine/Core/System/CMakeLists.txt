if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Dialog.hpp
	DynamicLibrary.hpp
	Environment.hpp
	Environment.cpp
	Jobs.hpp
	Jobs.cpp
	Process.hpp
	System.hpp
	System.cpp
	ThreadPool.hpp
	ThreadPool.cpp
	Window.hpp
	Window.cpp)

if(BUILD_CRASH)
	target_sources(IzEngine PRIVATE Crash.hpp)
endif()
