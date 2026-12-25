if(BUILD_TESTING)
	add_subdirectory(__test__)
endif()

target_sources(IzEngine PRIVATE
	Access.hpp
	Access.cpp
	Channel.hpp
	Server.hpp
	Server.cpp
	Tool.hpp)
