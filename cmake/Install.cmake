# iz_install(<target> [DESTINATION <folder>]): a program goes to the install folder with the DLLs it needs, a plugin
# with everything in its own folder that is not there already. Neither takes anything else of the build along.
function(iz_install TARGET)
	cmake_parse_arguments(ARG "" "DESTINATION" "" ${ARGN})
	get_filename_component(TOOLS ${CMAKE_LINKER} DIRECTORY)
	install(CODE "
		set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND \"${TOOLS}/dumpbin.exe\")
		set(IZ_FILE \"$<TARGET_FILE:${TARGET}>\")
		set(IZ_FOLDER \"${ARG_DESTINATION}\")")
	install(SCRIPT ${IzEngine_CMAKE}/InstallProgram.cmake)
endfunction()
