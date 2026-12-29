# iz_share_imgui(<client> <api>): with ImGui inside the client's DLL, its plugins use that one. <api> is the target the
# plugins link to. With ImGui as a DLL there is nothing to do.
function(iz_share_imgui CLIENT API)
	get_property(STATIC GLOBAL PROPERTY IZ_IMGUI_STATIC)
	if(STATIC)
		set_target_properties(${CLIENT} PROPERTIES
			LINK_LIBRARY_OVERRIDE "WHOLE_ARCHIVE,imgui::imgui,implot::implot")
		target_compile_definitions(${API} INTERFACE
			IMGUI_API=__declspec\(dllimport\) IMPLOT_API=__declspec\(dllimport\))
	endif()
endfunction()

# iz_install_retired(<folder>): installing takes away what APPLICATION_RETIRED names, or the next release has it again.
function(iz_install_retired FOLDER)
	if(APPLICATION_RETIRED)
		list(TRANSFORM APPLICATION_RETIRED PREPEND "${FOLDER}/" OUTPUT_VARIABLE FILES)
		string(JOIN "\" \"" FILES ${FILES})
		install(CODE "file(REMOVE \"${FILES}\")")
	endif()
endfunction()
