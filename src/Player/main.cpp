#include "Player.hpp"

#include "Engine/Core/Console/Console.hpp"
#include "Engine/Core/System/Dialog.hpp"

int main(int argc, char** argv)
{
	using namespace IzEngine;

	PlayerOptions options;
	const std::vector<std::string> arguments(argv + 1, argv + argc);
	for (size_t i = 0; i + 1 < arguments.size(); i += 2)
	{
		if (arguments[i] == "--package")
			options.Package = arguments[i + 1];
		else if (arguments[i] == "--picture")
			options.Picture = arguments[i + 1];
		else if (arguments[i] == "--seconds")
			options.Seconds = std::strtof(arguments[i + 1].c_str(), nullptr);
	}
	try
	{
		return Player::Run(options);
	}
	catch (const std::exception& e)
	{
		if (options.Picture.empty())
			Dialog::Message("The game could not start", e.what());
		else
			std::cerr << e.what() << std::endl;
		return 1;
	}
}
