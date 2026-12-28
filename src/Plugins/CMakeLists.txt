# The engine's own plugins. One cloned beside them has a solution of its own, see docs/plugins.md.
set(CMAKE_FOLDER Plugins)
add_subdirectory(GLTF)
add_subdirectory(Looks)
add_subdirectory(Media)
