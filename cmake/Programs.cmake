# A program with a plain main that opens no console window.
function(iz_no_console TARGET)
	set_target_properties(${TARGET} PROPERTIES WIN32_EXECUTABLE ON)
	if(MSVC)
		target_link_options(${TARGET} PRIVATE /ENTRY:mainCRTStartup)
	endif()
endfunction()

# The first icon of a program is the one its windows have.
function(iz_icon TARGET)
	if(WIN32)
		target_sources(${TARGET} PRIVATE ${IzEngine_SOURCE_DIR}/resources/icons/IzEngine.rc)
	endif()
endfunction()
