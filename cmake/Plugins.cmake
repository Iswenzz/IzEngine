# iz_plugin(<target> [COPY <file>...]): builds a target's DLL into the Editor's Plugins/<target> folder, beside its
# description, <target>.plugin.json from the target's own folder, and the shaders in a Shaders folder there.
function(iz_plugin TARGET)
	cmake_parse_arguments(ARG "" "" "COPY" ${ARGN})
	set(FOLDER ${IzEngine_BIN}/$<CONFIG>/Plugins/${TARGET})
	target_link_libraries(${TARGET} PRIVATE IzEngine)
	set_target_properties(${TARGET} PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY ${FOLDER}
		VS_DEBUGGER_COMMAND ${IzEngine_BIN}/$<CONFIG>/IzEngine.exe)
	add_custom_command(TARGET ${TARGET} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/${TARGET}.plugin.json ${ARG_COPY} ${FOLDER}
		VERBATIM)
	if(IS_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Shaders)
		file(GLOB SHADERS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/*.hlsl*)
		target_sources(${TARGET} PRIVATE ${SHADERS})
		set_source_files_properties(${SHADERS} PROPERTIES HEADER_FILE_ONLY ON)
		add_custom_command(TARGET ${TARGET} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${CMAKE_CURRENT_SOURCE_DIR}/Shaders ${FOLDER}/Shaders
			VERBATIM)
	endif()
	if(TARGET Editor)
		add_dependencies(Editor ${TARGET})
	endif()
	iz_install(${TARGET} DESTINATION Plugins/${TARGET})
endfunction()
