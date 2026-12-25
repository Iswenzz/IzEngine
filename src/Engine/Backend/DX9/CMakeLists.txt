if(BUILD_TESTING AND BUILD_SCENE)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Base.hpp
	Buffer.hpp
	Buffer.cpp
	Device.hpp
	Device.cpp
	Draw.cpp
	Painter.hpp
	Painter.cpp
	Program.hpp
	Program.cpp
	Readback.hpp
	Readback.cpp
	State.cpp
	StateBlock.hpp
	StateBlock.cpp
	Texture.hpp
	Texture.cpp
	Timer.hpp
	Timer.cpp
	Volatile.hpp
	Volatile.cpp)

target_link_libraries(IzEngine PUBLIC d3d9)


if(BUILD_OPENXR)
	target_sources(IzEngine PRIVATE
		XRCapture.hpp
		XRCapture.cpp
		XRBridge.hpp
		XRBridge.cpp
		XRD3D12Bridge.hpp
		XRD3D12Bridge.cpp)
endif()

if(BUILD_OPENXR AND BUILD_VULKAN)
	target_sources(IzEngine PRIVATE
		DXVK.hpp
		XRVulkanBridge.hpp
		XRVulkanBridge.cpp)
endif()
