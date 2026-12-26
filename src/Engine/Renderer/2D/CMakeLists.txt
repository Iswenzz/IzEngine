if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

iz_embed_shaders(2D
	Device.hlsli
	Draw2D.hlsl)

target_sources(IzEngine PRIVATE
	Draw2D.hpp
	Draw2D.cpp
	Element2D.hpp
	Element2D.cpp
	Font.hpp
	Font.cpp
	Group.hpp
	Group.cpp
	HUD.hpp
	HUD.cpp
	Text.hpp
	Text.cpp
	Textures.hpp
	Textures.cpp)

target_include_directories(IzEngine PRIVATE ${Stb_INCLUDE_DIR})
