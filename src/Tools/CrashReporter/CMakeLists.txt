add_executable(CrashReporter
	main.cpp
	Envelope.cpp
	Envelope.hpp
	Report.cpp
	Report.hpp
	Reporter.cpp
	Reporter.hpp
	CrashReporter.manifest)
iz_no_console(CrashReporter)

target_link_libraries(CrashReporter PRIVATE IzEngine)
target_link_options(CrashReporter PRIVATE /MANIFEST:EMBED "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/CrashReporter.manifest")

set_target_properties(CrashReporter PROPERTIES FOLDER Tools)
get_target_property(SOURCES CrashReporter SOURCES)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCES})
iz_icon(CrashReporter)
