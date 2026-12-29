cmake_minimum_required(VERSION 4.2)
project(IzEngine VERSION 1.0.0 LANGUAGES CXX)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

set(CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
set(IzEngine_CMAKE ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(ClangTools)
include(Clients)
include(Install)
include(Plugins)
include(Programs)
include(Resources)
include(Sdk)
include(Shaders)

option(BUILD_HOOKS "Build the packages of Memory's hooks and assembler" ON)
option(BUILD_NETWORK "Build HTTP and WebSocket" ON)
option(BUILD_CRASH "Build crash reports" ON)
option(BUILD_SCENE "Build scenes, their assets, plugins and renderer" ${PROJECT_IS_TOP_LEVEL})
option(BUILD_EXAMPLES "Build the example programs" ${PROJECT_IS_TOP_LEVEL})
option(BUILD_EDITOR "Build the Editor and its plugins, with the engine as a DLL" OFF)
option(BUILD_EDITOR_TESTS "Build the Editor's interface tests" OFF)

if(BUILD_CRASH AND NOT (BUILD_HOOKS AND BUILD_NETWORK))
	message(FATAL_ERROR "ERROR: BUILD_CRASH needs BUILD_HOOKS and BUILD_NETWORK.")
endif()

if(BUILD_JOLT AND NOT BUILD_SCENE)
	message(FATAL_ERROR "ERROR: BUILD_JOLT needs BUILD_SCENE.")
endif()

if(BUILD_MINIAUDIO AND NOT BUILD_SCENE)
	message(FATAL_ERROR "ERROR: BUILD_MINIAUDIO needs BUILD_SCENE.")
endif()

if(BUILD_EXAMPLES AND NOT BUILD_SCENE)
	message(FATAL_ERROR "ERROR: BUILD_EXAMPLES needs BUILD_SCENE.")
endif()

if(BUILD_EDITOR)
	if(NOT BUILD_SCENE)
		message(FATAL_ERROR "ERROR: BUILD_EDITOR needs BUILD_SCENE.")
	endif()
	if(NOT VCPKG_TARGET_TRIPLET MATCHES "-editor$")
		message(FATAL_ERROR "ERROR: BUILD_EDITOR needs the toolchain .vcpkg/x64-windows-editor.cmake.")
	endif()
	set(IzEngine_BIN ${CMAKE_BINARY_DIR}/bin)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${IzEngine_BIN})
	if(PROJECT_IS_TOP_LEVEL)
		set(CMAKE_VS_INCLUDE_INSTALL_TO_DEFAULT_BUILD ON)
		if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
			set(CMAKE_INSTALL_PREFIX ${CMAKE_BINARY_DIR}/install CACHE PATH "Where the finished Editor goes" FORCE)
		endif()
	endif()
endif()

find_package(glm CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(implot CONFIG REQUIRED)
find_package(libzippp CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(Stb REQUIRED)

if(BUILD_HOOKS)
	find_package(PolyHook_2 CONFIG REQUIRED)
endif()

if(BUILD_NETWORK)
	find_package(CURL REQUIRED)
endif()

if(BUILD_CRASH)
	find_package(sentry CONFIG REQUIRED)
endif()

if(BUILD_CEF)
	find_package(CEF REQUIRED)
endif()

if(BUILD_JOLT)
	find_package(Jolt CONFIG REQUIRED)
endif()

if(BUILD_OPENXR)
	find_package(OpenXR CONFIG REQUIRED)
endif()

if(BUILD_VULKAN)
	find_package(VulkanHeaders CONFIG REQUIRED)
endif()

if(BUILD_TESTING)
	include(CTest)
	find_package(GTest CONFIG REQUIRED)
	add_executable(IzEngine.Tests)
	set_target_properties(IzEngine.Tests PROPERTIES PROJECT_LABEL Engine.Tests FOLDER Tests)
	iz_icon(IzEngine.Tests)
	add_test(NAME IzEngine COMMAND IzEngine.Tests)

	target_link_libraries(IzEngine.Tests PRIVATE
		IzEngine
		GTest::gtest
		GTest::gtest_main
		GTest::gmock
		GTest::gmock_main)
	if(BUILD_EDITOR)
		target_compile_definitions(IzEngine.Tests PRIVATE
			TEST_PLUGINS="${CMAKE_BINARY_DIR}/bin/$<CONFIG>/TestPlugins"
			REAL_PLUGINS="${CMAKE_BINARY_DIR}/bin/$<CONFIG>/Plugins"
			TEST_SCENES="${PROJECT_SOURCE_DIR}/tests/scenes")
	endif()
endif()

add_subdirectory(src)

if(BUILD_EDITOR)
	iz_sdk()
endif()

if(BUILD_EDITOR)
	set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT Editor)
endif()

if(BUILD_EDITOR AND BUILD_TESTING)
	add_subdirectory(tests)
endif()

# For plugins that have a solution of their own
if(BUILD_EDITOR)
	set(PLUGIN_FEATURES ${VCPKG_MANIFEST_FEATURES})
	list(REMOVE_DUPLICATES PLUGIN_FEATURES)
	list(REMOVE_ITEM PLUGIN_FEATURES tests)
	export(TARGETS IzEngine FILE ${CMAKE_BINARY_DIR}/IzEngineTargets.cmake)
	configure_file(cmake/IzEngineConfig.cmake.in IzEngineConfig.cmake @ONLY)
	configure_file(cmake/IzEngineToolchain.cmake.in IzEngineToolchain.cmake @ONLY)
endif()
