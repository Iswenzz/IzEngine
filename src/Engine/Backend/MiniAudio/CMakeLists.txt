target_sources(IzEngine PRIVATE
	Library.cpp
	Library.hpp
	Mixer.hpp
	Mixer.cpp)

target_compile_definitions(IzEngine PRIVATE BUILD_MINIAUDIO)
set_source_files_properties(Library.cpp TARGET_DIRECTORY IzEngine PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
