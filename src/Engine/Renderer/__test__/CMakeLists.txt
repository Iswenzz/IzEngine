target_sources(IzEngine.Tests PRIVATE
	Frames.test.cpp)

if(BUILD_SCENE)
	target_sources(IzEngine.Tests PRIVATE
		Flip/FLIP.h
		Flip/Flip.hpp
		Flip/Flip.cpp
		Flip/Flip.test.cpp)
endif()
