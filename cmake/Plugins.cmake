# iz_plugin(<target> [COPY <file>...]): builds a target's DLL into the Editor's Plugins/<target> folder, beside its
# description, <target>.plugin.json from the target's own folder.
function(iz_plugin TARGET)
	cmake_parse_arguments(ARG "" "" "COPY" ${ARGN})
	set(FOLDER ${IzEngine_BIN}/$<CONFIG>/Plugins/${TARGET})
	target_link_libraries(${TARGET} PRIVATE IzEngine)
	set_target_properties(${TARGET} PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY ${FOLDER}
		VS_DEBUGGER_COMMAND ${IzEngine_BIN}/$<CONFIG>/Editor.exe)
	add_custom_command(TARGET ${TARGET} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/${TARGET}.plugin.json ${ARG_COPY} ${FOLDER}
		VERBATIM)
	if(TARGET Editor)
		add_dependencies(Editor ${TARGET})
	endif()
endfunction()
