add_subdirectory(Engine)

add_subdirectory(Tools)

if(BUILD_EXAMPLES)
	add_subdirectory(Examples)
endif()

if(BUILD_EDITOR)
	add_subdirectory(Editor)
	add_subdirectory(Player)
	add_subdirectory(Plugins)
endif()
