if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

iz_embed_shaders(3D
	Cluster.hlsl
	Common.hlsli
	Decal.hlsl
	Deferred.hlsl
	Lighting.hlsli
	Occlusion.hlsl
	Overlay.hlsl
	Post.hlsl
	Probe.hlsl
	Sky.hlsl
	Surface.hlsl
	Water.hlsl)

target_sources(IzEngine PRIVATE
	Constants.hpp
	DrawScene.hpp
	DrawScene.cpp
	Lighting.cpp
	Meshes.cpp
	Passes.cpp
	Picking.cpp
	Resources.hpp
	Resources.cpp
	SceneRenderer.hpp
	SceneRenderer.cpp
	SceneRendererImpl.hpp)
