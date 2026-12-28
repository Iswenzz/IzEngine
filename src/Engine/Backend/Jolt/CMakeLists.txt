target_sources(IzEngine PRIVATE
	Base.hpp
	Convert.hpp
	Shape.cpp
	Space.hpp
	Space.cpp
	Walker.hpp
	Walker.cpp)

target_compile_definitions(IzEngine PRIVATE BUILD_JOLT)

# Inside a DLL it is nobody else's business.
if(BUILD_EDITOR)
	target_link_libraries(IzEngine PRIVATE Jolt::Jolt)
else()
	target_link_libraries(IzEngine PUBLIC Jolt::Jolt)
endif()
