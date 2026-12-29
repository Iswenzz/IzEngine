if(BUILD_EDITOR)
	add_library(IzEngine SHARED)
	target_compile_definitions(IzEngine PRIVATE API=EXPORT INTERFACE API=IMPORT)
	# What an exported class holds of the standard library: its users are built with the same one.
	target_compile_options(IzEngine PUBLIC $<$<CXX_COMPILER_ID:MSVC>:/wd4251 /wd4275>)
	# All of ImGui is in here, also what only a plugin calls. Whoever uses the engine takes just its headers.
	target_compile_definitions(IzEngine
		PRIVATE IMGUI_API=__declspec\(dllexport\) IMPLOT_API=__declspec\(dllexport\)
		INTERFACE IMGUI_API=__declspec\(dllimport\) IMPLOT_API=__declspec\(dllimport\))
	target_link_libraries(IzEngine
		PRIVATE imgui::imgui implot::implot libzippp::libzippp
		INTERFACE $<COMPILE_ONLY:imgui::imgui> $<COMPILE_ONLY:implot::implot>)
	set_target_properties(IzEngine PROPERTIES
		LINK_LIBRARY_OVERRIDE "WHOLE_ARCHIVE,imgui::imgui,implot::implot")
else()
	add_library(IzEngine OBJECT)
	target_link_libraries(IzEngine PUBLIC imgui::imgui implot::implot libzippp::libzippp)
	get_target_property(IMGUI_TYPE imgui::imgui TYPE)
	if(IMGUI_TYPE STREQUAL "STATIC_LIBRARY")
		set_property(GLOBAL PROPERTY IZ_IMGUI_STATIC ON)
	endif()
endif()

add_subdirectory(Assets)
add_subdirectory(Backend)
add_subdirectory(Core)
add_subdirectory(MCP)
add_subdirectory(Platform)
add_subdirectory(Plugins)
add_subdirectory(Renderer)

if(BUILD_SCENE)
	add_subdirectory(Audio)
	add_subdirectory(Physics)
	add_subdirectory(Play)
	add_subdirectory(Scene)
endif()

target_sources(IzEngine PRIVATE Common.hpp)
target_precompile_headers(IzEngine PRIVATE Common.hpp)
target_include_directories(IzEngine PUBLIC ..)

target_compile_definitions(IzEngine PUBLIC
	APPLICATION_ID="$<IF:$<BOOL:${APPLICATION_ID}>,${APPLICATION_ID},IzEngine>"
	APPLICATION_VERSION="${APPLICATION_VERSION}"
	$<$<BOOL:${ENABLE_API}>:ENABLE_API>
	$<$<BOOL:${PLATFORM_WINDOWS}>:PLATFORM_WINDOWS>
	$<$<BOOL:${GRAPHICS_API_DX9}>:GRAPHICS_API_DX9>
	$<$<BOOL:${GRAPHICS_API_DX11}>:GRAPHICS_API_DX11>
	$<$<BOOL:${BUILD_SCENE}>:BUILD_SCENE>
	$<$<BOOL:${BUILD_VULKAN}>:BUILD_VULKAN>
	SENTRY_DSN="${SENTRY_DSN}"
	CMAKE_BINARY_DIR="${CMAKE_BINARY_DIR}")
if(APPLICATION_NAME)
	target_compile_definitions(IzEngine PUBLIC APPLICATION_NAME="${APPLICATION_NAME}")
endif()
if(APPLICATION_RETIRED)
	string(JOIN "|" RETIRED ${APPLICATION_RETIRED})
	target_compile_definitions(IzEngine PRIVATE APPLICATION_RETIRED="${RETIRED}")
endif()

target_link_libraries(IzEngine PUBLIC
    glm::glm
    nlohmann_json::nlohmann_json
    $<$<BOOL:${BUILD_HOOKS}>:asmjit::asmjit>
    $<$<BOOL:${BUILD_NETWORK}>:CURL::libcurl>
    $<$<BOOL:${BUILD_HOOKS}>:PolyHook_2::PolyHook_2>
    $<$<BOOL:${BUILD_CRASH}>:sentry::sentry>
    $<$<BOOL:${BUILD_CEF}>:CEF::CEF>
    $<$<BOOL:${BUILD_OPENXR}>:OpenXR::headers>
    $<$<BOOL:${BUILD_OPENXR}>:OpenXR::openxr_loader>
    $<$<BOOL:${BUILD_VULKAN}>:Vulkan::Headers>
    $<$<AND:$<BOOL:${BUILD_OPENXR}>,$<BOOL:${PLATFORM_WINDOWS}>>:d3d11>
    $<$<AND:$<BOOL:${BUILD_OPENXR}>,$<BOOL:${PLATFORM_WINDOWS}>>:dxgi>
    $<$<BOOL:${PLATFORM_WINDOWS}>:advapi32>
    $<$<BOOL:${PLATFORM_WINDOWS}>:DbgHelp>
    $<$<BOOL:${PLATFORM_WINDOWS}>:dwmapi>
    $<$<BOOL:${PLATFORM_WINDOWS}>:ws2_32>)

set_target_properties(IzEngine PROPERTIES PROJECT_LABEL Engine)
get_target_property(SOURCES IzEngine SOURCES)
set(SHADERS ${SOURCES})
list(FILTER SHADERS INCLUDE REGEX "^${PROJECT_SOURCE_DIR}/resources/")
list(FILTER SOURCES EXCLUDE REGEX "Embedded.*Shaders|^${PROJECT_SOURCE_DIR}/resources/")
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})
source_group(TREE ${PROJECT_SOURCE_DIR}/resources PREFIX resources FILES ${SHADERS})
