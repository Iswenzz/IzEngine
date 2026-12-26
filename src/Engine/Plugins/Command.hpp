#pragma once
#include "Engine/Core/Common.hpp"

namespace IzEngine
{
	struct Command
	{
		std::string Name;
		std::string Label;
		std::string Help;
		std::string Icon;
		std::string Shortcut; // "Ctrl+Shift+S"; the user may change it.
		std::function<void(const std::vector<std::string>& arguments)> Run;
		std::function<bool()> IsEnabled;
		std::function<bool()> IsChecked;
	};

	struct MenuItem
	{
		std::string Path;
		std::string Command;
		int Order = 0;
	};

	struct ToolbarButton
	{
		std::string Command;
		std::string Group;
		int Order = 0;
		bool ShowLabel = false;
	};
}
