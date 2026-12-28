# The same program on each API.
function(add_example API)
	add_executable(Example.${API} Example.cpp)
	iz_no_console(Example.${API})
	iz_icon(Example.${API})
	target_compile_definitions(Example.${API} PRIVATE EXAMPLE_API=${API})
	target_link_libraries(Example.${API} PRIVATE IzEngine)
	set_target_properties(Example.${API} PROPERTIES FOLDER Examples)
endfunction()

if(GRAPHICS_API_DX9)
	add_example(DX9)
endif()

if(GRAPHICS_API_DX11)
	add_example(DX11)
endif()
