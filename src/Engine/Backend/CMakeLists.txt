add_subdirectory(ImGUI)

if(GRAPHICS_API_DX9)
	add_subdirectory(DX9)
endif()

if(GRAPHICS_API_DX11)
	add_subdirectory(DX11)
endif()

if(BUILD_OPENXR)
	add_subdirectory(OpenXR)
endif()
