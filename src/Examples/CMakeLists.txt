# The same program on each API.
function(add_example NAME)
	add_executable(${NAME} WIN32 Example.hpp Example.cpp ${NAME}.cpp)
	target_link_libraries(${NAME} PRIVATE IzEngine)

	# Tree
	set_target_properties(${NAME} PROPERTIES FOLDER Examples)
	get_target_property(SOURCES ${NAME} SOURCES)
	source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})

	if(BUILD_TESTING)
		add_test(NAME ${NAME} COMMAND ${NAME} "${CMAKE_CURRENT_BINARY_DIR}/${NAME}.png")
	endif()
endfunction()

if(GRAPHICS_API_DX9)
	add_example(Example.DX9)
endif()

if(GRAPHICS_API_DX11)
	add_example(Example.DX11)
endif()
