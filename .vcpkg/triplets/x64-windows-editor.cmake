# Packages go into the DLL or program that uses them, and all of those share one C++ runtime.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)

# There must be only one ImGui, so IzEngine.dll has it and gives its functions to the Editor and the plugins.
if(PORT MATCHES "^(imgui|implot)$")
	set(VCPKG_C_FLAGS "")
	set(VCPKG_CXX_FLAGS "/DIMGUI_API=__declspec(dllexport) /DIMPLOT_API=__declspec(dllexport)")
endif()
