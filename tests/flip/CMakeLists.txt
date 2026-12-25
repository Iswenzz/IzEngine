# FLIP.h is src/cpp/FLIP.h of github.com/NVlabs/flip, unchanged.
add_executable(Flip
	FLIP.h
	Flip.cpp)

target_precompile_headers(Flip PRIVATE ${PROJECT_SOURCE_DIR}/src/Engine/Core/Common.hpp)
target_link_libraries(Flip PRIVATE IzEngine)
set_target_properties(Flip PROPERTIES FOLDER Tests)
