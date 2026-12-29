if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Assembler.hpp
	CodeWriter.hpp
	Function.hpp
	Hook.hpp
	Memory.hpp
	PointerSwap.hpp
	PointerSwap.cpp
	Signature.hpp
	StackCanary.cpp
	StackCanary.hpp)

if(BUILD_HOOKS)
	target_sources(IzEngine PRIVATE
		LiveDetour.cpp
		LiveDetour.hpp)
endif()
