# The manifest by its full path: the interface tests are built from the same list.
add_executable(Editor main.cpp ${CMAKE_CURRENT_SOURCE_DIR}/Editor.manifest)
iz_no_console(Editor)
# IzEngine.exe beside IzEngine.dll, so only one of them can write IzEngine.pdb.
set_target_properties(Editor PROPERTIES OUTPUT_NAME IzEngine PDB_NAME Editor)

add_subdirectory(Core)
add_subdirectory(Interface)
add_subdirectory(MCP)
add_subdirectory(Panels)
add_subdirectory(Viewport)

target_precompile_headers(Editor PRIVATE ../Engine/Core/Common.hpp)
target_link_libraries(Editor PRIVATE IzEngine)

add_custom_command(TARGET Editor POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
	"${PROJECT_SOURCE_DIR}/resources/fonts" "$<TARGET_FILE_DIR:Editor>/Resources/Fonts")

iz_install(Editor)
install(DIRECTORY "${PROJECT_SOURCE_DIR}/resources/fonts/" DESTINATION Resources/Fonts)

if(BUILD_EDITOR_TESTS)
	add_subdirectory(__test__)
endif()

get_target_property(SOURCES Editor SOURCES)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})

# Last, as source_group takes no file from outside this folder.
iz_icon(Editor)
