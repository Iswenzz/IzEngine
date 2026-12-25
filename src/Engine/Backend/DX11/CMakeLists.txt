target_sources(IzEngine PRIVATE
	Base.hpp
	Buffer.hpp
	Buffer.cpp
	Device.hpp
	Device.cpp
	Draw.cpp
	Painter.hpp
	Painter.cpp
	Program.hpp
	Program.cpp
	Readback.hpp
	Readback.cpp
	State.cpp
	Texture.hpp
	Texture.cpp
	Timer.hpp
	Timer.cpp)

target_link_libraries(IzEngine PUBLIC d3d11 dxgi dxguid)

