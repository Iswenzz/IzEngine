# iz_plugin(<target> [COPY <file>...]): builds a target's DLL into the Editor's Plugins/<target> folder, beside its
# description, <target>.plugin.json from the target's own folder, and shaders.zip, packed from a Shaders folder there.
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
		set(STAGE ${CMAKE_CURRENT_BINARY_DIR}/Pack)
		file(MAKE_DIRECTORY ${STAGE})
		add_custom_command(
			OUTPUT ${FOLDER}/shaders.zip
			COMMAND ${CMAKE_COMMAND} -DDIRS=${CMAKE_CURRENT_SOURCE_DIR}/Shaders -DTOP=Shaders
				-DOUTPUT=${FOLDER}/shaders.zip -P ${IZ_PACK_RESOURCES}
			WORKING_DIRECTORY ${STAGE}
			DEPENDS ${SHADERS} ${IZ_PACK_RESOURCES}
			COMMENT "Packing shaders.zip"
			VERBATIM)
		target_sources(${TARGET} PRIVATE ${SHADERS} ${FOLDER}/shaders.zip)
		set_source_files_properties(${SHADERS} PROPERTIES HEADER_FILE_ONLY ON)
	endif()
	if(TARGET Editor)
		add_dependencies(Editor ${TARGET})
	endif()
	iz_install(${TARGET} DESTINATION Plugins/${TARGET})
endfunction()
