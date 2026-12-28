# "ctest -L picture" runs these alone, "-LE picture" leaves them out.
find_program(PWSH pwsh)
if(NOT PWSH)
	message(STATUS "PowerShell 7 is missing: the tests that start the Editor are left out")
	return()
endif()

set(BIN ${CMAKE_BINARY_DIR}/bin/$<CONFIG>)
set(OUT ${CMAKE_BINARY_DIR}/tests)

add_test(NAME Editor.BrokenPlugins
	COMMAND ${PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/plugins.ps1 -Bin ${BIN} -Out ${OUT}/plugins)
add_test(NAME Editor.Start
	COMMAND ${PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/start.ps1 -Bin ${BIN} -Out ${OUT}/start)
add_test(NAME Editor.MCP
	COMMAND ${PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/mcp.ps1 -Bin ${BIN} -Out ${OUT}/mcp)
add_test(NAME Editor.Features
	COMMAND ${PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/features.ps1 -Bin ${BIN} -Out ${OUT}/features)
add_test(NAME Editor.LeftWork
	COMMAND ${PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/left.ps1 -Bin ${BIN} -Out ${OUT}/left)
add_test(NAME Render.Pictures
	COMMAND ${PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/render.ps1 -Check furnace,warp,dx9,debug,reset
		-Bin ${BIN} -Out ${OUT}/render)
add_test(NAME Render.Cycles
	COMMAND ${PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/render.ps1 -Check cycles -Bin ${BIN} -Out ${OUT}/cycles)

if(BUILD_EDITOR_TESTS)
	add_test(NAME Editor.Interface
		COMMAND EditorTests ${CMAKE_CURRENT_SOURCE_DIR}/editor.json all ${OUT}/interface)
	set_tests_properties(Editor.Interface PROPERTIES LABELS picture RUN_SERIAL TRUE TIMEOUT 1800)
endif()

# They share the graphics card.
set_tests_properties(Editor.BrokenPlugins Editor.Start Editor.MCP Editor.Features Editor.LeftWork Render.Pictures Render.Cycles PROPERTIES
	LABELS picture RUN_SERIAL TRUE SKIP_RETURN_CODE 77 TIMEOUT 3600)
