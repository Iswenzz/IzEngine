#include "Editor/Core/App.hpp"
#include "Editor/Core/Batch.hpp"
#include "Editor/MCP/Service.hpp"

#include "Engine/Core/Console/Console.hpp"

#include <iostream>

int main(int argc, char** argv)
{
	const std::vector<std::string> arguments(argv + 1, argv + argc);
	if (!arguments.empty() && arguments[0].starts_with("-"))
		IzEngine::Console::Attach();

	try
	{
		if (!arguments.empty() && arguments[0] == "--batch")
			return arguments.size() >= 2
				? IzEngine::Editor::Batch::Run(arguments[1], arguments.size() > 2 ? arguments[2] : "")
				: 1;
		if (!arguments.empty() && arguments[0] == "--mcp")
			return IzEngine::Editor::Service::Run({ arguments.begin() + 1, arguments.end() });
		if (!arguments.empty() && (arguments[0] == "--help" || arguments[0] == "-h"))
		{
			IzEngine::Editor::App::Help(std::cout);
			return 0;
		}
		return IzEngine::Editor::App::Run(arguments);
	}
	catch (const std::exception& e)
	{
		std::cerr << "IzEngine: " << e.what() << std::endl;
		return 2;
	}
}
