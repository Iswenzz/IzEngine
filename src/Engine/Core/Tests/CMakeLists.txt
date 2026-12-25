target_sources(IzEngine.Tests PRIVATE
	Base.hpp
	Tests.cpp)

target_precompile_headers(IzEngine.Tests PRIVATE
	Base.hpp)

target_compile_definitions(IzEngine.Tests PRIVATE TEST_RESOURCES="${PROJECT_SOURCE_DIR}/resources")
