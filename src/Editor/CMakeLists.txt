add_executable(Editor main.cpp)

add_subdirectory(Core)
add_subdirectory(Interface)
add_subdirectory(MCP)
add_subdirectory(Panels)
add_subdirectory(Platform)
add_subdirectory(Viewport)

target_precompile_headers(Editor PRIVATE ../Engine/Core/Common.hpp)
target_link_libraries(Editor PRIVATE IzEngine)

add_custom_command(TARGET Editor POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
	"${PROJECT_SOURCE_DIR}/resources/fonts" "$<TARGET_FILE_DIR:Editor>/Resources/Fonts")

if(BUILD_EDITOR_TESTS)
	add_subdirectory(__test__)
endif()

get_target_property(SOURCES Editor SOURCES)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})
