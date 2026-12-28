# iz_game(<target> <source>...): the code of a game as a plugin, which the Editor loads and a finished game brings along.
function(iz_game TARGET)
	set(FOLDER ${CMAKE_BINARY_DIR}/Plugins/${TARGET})
	add_library(${TARGET} SHARED ${ARGN} ${IzEngine_MODULE})
	target_compile_features(${TARGET} PRIVATE cxx_std_23)
	target_include_directories(${TARGET} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
	target_include_directories(${TARGET} SYSTEM PRIVATE ${IzEngine_INCLUDE})
	target_compile_definitions(${TARGET} PRIVATE ${IzEngine_DEFINITIONS})
	target_compile_options(${TARGET} PRIVATE ${IzEngine_OPTIONS})
	target_link_libraries(${TARGET} PRIVATE ${IzEngine_LIBRARIES})
	target_precompile_headers(${TARGET} PRIVATE <Engine/Play/GameCode.hpp>)
	set_target_properties(${TARGET} PROPERTIES
		CXX_SCAN_FOR_MODULES OFF
		RUNTIME_OUTPUT_DIRECTORY $<1:${FOLDER}>)
	file(CONFIGURE OUTPUT ${FOLDER}/${TARGET}.plugin.json CONTENT [[{
	"Name": "@TARGET@",
	"Label": "@TARGET@",
	"Version": "1.0",
	"Description": "The code of this game",
	"Interface": @IzEngine_INTERFACE@
}
]] @ONLY)
endfunction()
