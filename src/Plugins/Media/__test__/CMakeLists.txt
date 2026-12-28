target_sources(IzEngine.Tests PRIVATE
	Media.test.cpp)
if(BUILD_MINIAUDIO)
	set_source_files_properties(Media.test.cpp TARGET_DIRECTORY IzEngine.Tests PROPERTIES COMPILE_DEFINITIONS TEST_AUDIO)
endif()
add_dependencies(IzEngine.Tests Media)
