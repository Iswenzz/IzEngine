# iz_embed_shaders(<name> <folder>...): the C++ side registers them as Embedded<name>Shaders.
set(IZ_EMBED_SHADERS ${CMAKE_CURRENT_LIST_DIR}/EmbedShaders.cmake CACHE INTERNAL "")

function(iz_embed_shaders NAME)
	set(FOLDERS)
	set(PATTERNS)
	foreach(FOLDER ${ARGN})
		list(APPEND FOLDERS ${PROJECT_SOURCE_DIR}/resources/shaders/${FOLDER})
		list(APPEND PATTERNS ${PROJECT_SOURCE_DIR}/resources/shaders/${FOLDER}/*.hlsl
			${PROJECT_SOURCE_DIR}/resources/shaders/${FOLDER}/*.hlsli)
	endforeach()
	file(GLOB SHADERS CONFIGURE_DEPENDS ${PATTERNS})
	set(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/Embedded${NAME}Shaders.cpp)
	string(JOIN "|" FOLDER_ARG ${FOLDERS})
	add_custom_command(
		OUTPUT ${OUTPUT}
		COMMAND ${CMAKE_COMMAND} -DNAME=${NAME} -DFOLDERS=${FOLDER_ARG} -DOUTPUT=${OUTPUT} -P ${IZ_EMBED_SHADERS}
		DEPENDS ${SHADERS} ${IZ_EMBED_SHADERS}
		COMMENT "Embedding ${NAME} shaders"
		VERBATIM)
	add_custom_target(IzEngine.${NAME}Shaders DEPENDS ${OUTPUT})
	set_target_properties(IzEngine.${NAME}Shaders PROPERTIES PROJECT_LABEL Engine.${NAME}Shaders FOLDER Resources)
	add_dependencies(IzEngine IzEngine.${NAME}Shaders)

	set_source_files_properties(${SHADERS} TARGET_DIRECTORY IzEngine
		PROPERTIES HEADER_FILE_ONLY ON VS_TOOL_OVERRIDE None)
	set_source_files_properties(${OUTPUT} TARGET_DIRECTORY IzEngine
		PROPERTIES GENERATED ON SKIP_PRECOMPILE_HEADERS ON)
	target_sources(IzEngine PRIVATE ${OUTPUT} ${SHADERS})
endfunction()
