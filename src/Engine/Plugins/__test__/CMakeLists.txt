target_sources(IzEngine.Tests PRIVATE
	Manager.test.cpp
	Registry.test.cpp
	Reload.test.cpp)

target_compile_definitions(IzEngine.Tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)

if(BUILD_EDITOR)
	add_subdirectory(Samples)
endif()
