# iz_sdk(): writes SDK/IzEngine.cmake beside the Editor, with which a game's code is built against this engine, and
# installs one that needs neither this repository nor any of its packages.
function(iz_sdk)
	set(HEADER ${IzEngine_SOURCE_DIR}/src/Engine/Plugins/Plugin.hpp)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${HEADER})
	file(READ ${HEADER} PLUGIN)
	string(REGEX MATCH "PluginInterface = ([0-9]+)" MATCHED "${PLUGIN}")
	set(INTERFACE ${CMAKE_MATCH_1})

	# Its properties are those of anyone who uses the engine.
	add_library(IzEngine.Sdk OBJECT EXCLUDE_FROM_ALL ${IzEngine_SOURCE_DIR}/src/Engine/Play/GameModule.cpp)
	target_link_libraries(IzEngine.Sdk PRIVATE IzEngine)
	set(DEFINITIONS
		"$<FILTER:$<TARGET_PROPERTY:IzEngine.Sdk,COMPILE_DEFINITIONS>,EXCLUDE,^(CMAKE_BINARY_DIR|SENTRY_DSN)=>")
	set(OPTIONS "$<TARGET_PROPERTY:IzEngine.Sdk,COMPILE_OPTIONS>")
	set(LIBRARIES IzEngine imgui::imgui implot::implot)

	set(FILES "")
	set(NAMES "")
	foreach(LIBRARY IN LISTS LIBRARIES)
		list(APPEND FILES "$<TARGET_LINKER_FILE:${LIBRARY}>")
		list(APPEND NAMES "\${CMAKE_CURRENT_LIST_DIR}/lib/$<TARGET_LINKER_FILE_NAME:${LIBRARY}>")
	endforeach()
	set(COMMON "# Made with the engine. Include it, and call iz_game.
set(IzEngine_CONFIG $<CONFIG>)
set(IzEngine_GENERATOR \"${CMAKE_GENERATOR}\")
set(IzEngine_PLATFORM \"${CMAKE_GENERATOR_PLATFORM}\")
set(IzEngine_INTERFACE ${INTERFACE})
set(IzEngine_DEFINITIONS [==[${DEFINITIONS}]==])
set(IzEngine_OPTIONS [==[${OPTIONS}]==])
")
	file(GENERATE OUTPUT ${IzEngine_BIN}/$<CONFIG>/SDK/IzEngine.cmake CONTENT "${COMMON}
set(IzEngine_INCLUDE [==[$<REMOVE_DUPLICATES:$<TARGET_PROPERTY:IzEngine.Sdk,INCLUDE_DIRECTORIES>>]==])
set(IzEngine_LIBRARIES \"${FILES}\")
set(IzEngine_MODULE \"${IzEngine_SOURCE_DIR}/src/Engine/Play/GameModule.cpp\")
include(\"${IzEngine_CMAKE}/Game.cmake\")
")
	file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/sdk/$<CONFIG>/IzEngine.cmake CONTENT "${COMMON}
set(IzEngine_INCLUDE \"\${CMAKE_CURRENT_LIST_DIR}/include\")
set(IzEngine_LIBRARIES \"${NAMES}\")
set(IzEngine_MODULE \"\${CMAKE_CURRENT_LIST_DIR}/GameModule.cpp\")
include(\"\${CMAKE_CURRENT_LIST_DIR}/Game.cmake\")
")
	set(PACKAGES ${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/include)
	install(FILES ${CMAKE_BINARY_DIR}/sdk/$<CONFIG>/IzEngine.cmake ${IzEngine_CMAKE}/Game.cmake
		${IzEngine_SOURCE_DIR}/src/Engine/Play/GameModule.cpp DESTINATION SDK)
	install(FILES ${FILES} DESTINATION SDK/lib)
	install(DIRECTORY ${IzEngine_SOURCE_DIR}/src/Engine DESTINATION SDK/include
		FILES_MATCHING PATTERN "*.hpp" PATTERN "__test__" EXCLUDE)
	install(DIRECTORY ${PACKAGES}/glm ${PACKAGES}/nlohmann DESTINATION SDK/include)
	file(GLOB INTERFACE_HEADERS ${PACKAGES}/im*.h)
	install(FILES ${INTERFACE_HEADERS} DESTINATION SDK/include)
endfunction()
