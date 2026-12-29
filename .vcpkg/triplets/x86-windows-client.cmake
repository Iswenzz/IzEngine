# Packages go into the client's DLL. It shares one C++ runtime with its plugins.
set(VCPKG_TARGET_ARCHITECTURE x86)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)

# Chromium comes as DLLs only.
if(PORT STREQUAL "cef")
	set(VCPKG_LIBRARY_LINKAGE dynamic)
endif()

# There must be only one ImGui, so the client has it and gives its functions to the plugins: see iz_share_imgui.
if(PORT MATCHES "^(imgui|implot)$")
	set(VCPKG_C_FLAGS "")
	set(VCPKG_CXX_FLAGS "/DIMGUI_API=__declspec(dllexport) /DIMPLOT_API=__declspec(dllexport)")
endif()
