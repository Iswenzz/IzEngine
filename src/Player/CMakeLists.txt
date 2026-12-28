# What a finished game starts with. The Editor's export puts its scene beside it.
add_executable(Player
	main.cpp
	Player.hpp
	Player.cpp)
iz_no_console(Player)

target_precompile_headers(Player PRIVATE ../Engine/Core/Common.hpp)
target_link_libraries(Player PRIVATE IzEngine)
iz_install(Player)
iz_icon(Player)
