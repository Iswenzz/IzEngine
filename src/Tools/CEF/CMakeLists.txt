add_executable(CEF main.cpp CEF.manifest)
iz_no_console(CEF)

target_link_libraries(CEF PRIVATE CEF::CEF)
target_link_options(CEF PRIVATE /MANIFEST:EMBED "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/CEF.manifest")

set_target_properties(CEF PROPERTIES FOLDER Tools)
get_target_property(SOURCES CEF SOURCES)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})
iz_icon(CEF)
