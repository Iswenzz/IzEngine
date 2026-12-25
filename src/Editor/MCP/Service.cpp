#include "Service.hpp"

#include "Engine/Core/System/Jobs.hpp"

#include <charconv>
#include <iostream>

namespace IzEngine::Editor
{
	Service::Service(App& app, Scope<MCP::Channel> channel, MCP::Access access)
		: Whole(app), Line(std::move(channel)), Protocol(Tools::Instructions()),
		  Offered(app.Work(), std::move(access), &app)
	{
		Offered.Register(Protocol);
		Protocol.Wait = [this]
		{
			if (Window::IsHidden)
			{
				Whole.Work().Update();
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
			}
			else if (!Whole.Frame())
				throw std::runtime_error("the Editor was closed");
		};
	}

	// Never the project itself, whose plugins the Editor loads.
	MCP::Access Service::Allowed(Session& session, std::vector<std::filesystem::path> folders)
	{
		if (folders.empty())
		{
			const nlohmann::json& config = session.Settings("MCP");
			for (const nlohmann::json& folder : config.value("Folders", nlohmann::json::array()))
			{
				if (folder.is_string())
					folders.emplace_back(folder.get<std::string>());
			}
		}
		if (folders.empty())
			folders.push_back(session.Project / "Exports");
		return MCP::Access(folders);
	}

	// A tool that waits draws frames meanwhile, which come back here.
	void Service::Update(std::chrono::milliseconds wait)
	{
		if (Answering)
			return;

		Answering = true;
		for (const std::string& line : Line->Take(wait))
		{
			const std::string answer = Protocol.Handle(line);
			if (!answer.empty())
				Line->Send(answer);
		}
		Answering = false;
	}

	bool Service::IsOpen() const
	{
		return Line->IsOpen();
	}

	bool Service::IsAnswering() const
	{
		return Answering;
	}

	int Service::Run(const std::vector<std::string>& arguments)
	{
		AppOptions options;
		options.Project = Session::HomeFolder();
		options.Window.Hidden = true;

		std::vector<std::filesystem::path> folders;
		for (size_t i = 0; i < arguments.size(); i++)
		{
			const std::string& argument = arguments[i];
			const bool more = i + 1 < arguments.size();

			if (argument == "--attach")
			{
				uint32_t process = 0;
				if (more)
					std::from_chars(arguments[i + 1].data(), arguments[i + 1].data() + arguments[i + 1].size(),
						process);
				return MCP::Channel::Bridge("Editor", process);
			}
			if (argument == "--project" && more)
				options.Project = std::filesystem::absolute(arguments[++i]);
			else if (argument == "--root" && more)
				folders.push_back(std::filesystem::absolute(arguments[++i]));
			else if (argument == "--plugins" && more)
				options.Plugins.push_back(std::filesystem::absolute(arguments[++i]));
			else if (argument == "--dx9")
				options.Device.Api = RHI::Api::DX9;
			else if (argument == "--software")
				options.Device.Software = true;
			else
			{
				App::Help(std::cerr);
				return 1;
			}
		}
		// First of all, so that nothing else ever writes between the messages.
		Scope<MCP::Channel> channel = MCP::Channel::Standard();
		App app(options);
		Service service(app, std::move(channel), Allowed(app.Work(), std::move(folders)));

		for (bool open = true; open;)
		{
			open = service.IsOpen();
			service.Update(std::chrono::milliseconds(20));
			app.Work().Update();
		}
		return 0;
	}
}
