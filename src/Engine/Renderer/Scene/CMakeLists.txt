if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

iz_embed_shaders(Scene Scene)

target_sources(IzEngine PRIVATE
	Constants.hpp
	DrawScene.hpp
	DrawScene.cpp
	Lighting.cpp
	Meshes.cpp
	Passes.cpp
	Picking.cpp
	Renderer.hpp
	Renderer.cpp
	RendererImpl.hpp
	Resources.hpp
	Resources.cpp)
