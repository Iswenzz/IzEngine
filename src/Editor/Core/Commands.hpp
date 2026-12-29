#pragma once
#include "Session.hpp"

namespace IzEngine::Editor
{
	class Commands
	{
	public:
		static constexpr const char* Owner = "Editor";

		static void Register(Session& session);
		static void Remove();
		static bool Run(Session& session, const std::string& name, const std::vector<std::string>& arguments = {});

	private:
		static void Add(Command command);
		static void Toggle(const std::string& name, const std::string& label, const std::string& shortcut,
			const std::string& help, bool& value);
		static void RegisterFile(Session& session);
		static void RegisterEdit(Session& session);
		static void RegisterCreate(Session& session);
		static void RegisterView(Session& session);
		static void RegisterPlay(Session& session);
		static void RegisterPackage(Session& session);
	};
}
