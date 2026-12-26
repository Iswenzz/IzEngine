# A program with a plain main that opens no console window.
function(iz_no_console TARGET)
	set_target_properties(${TARGET} PROPERTIES WIN32_EXECUTABLE ON)
	if(MSVC)
		target_link_options(${TARGET} PRIVATE /ENTRY:mainCRTStartup)
	endif()
endfunction()
