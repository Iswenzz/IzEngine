#include "Plugin.hpp"

namespace IzEngine
{
	PluginContext::PluginContext(std::string plugin, std::filesystem::path folder, IEditor* editor)
		: Plugin(std::move(plugin)), Home(std::move(folder)), Host(editor)
	{
	}

	const std::string& PluginContext::Name() const
	{
		return Plugin;
	}

	const std::filesystem::path& PluginContext::Folder() const
	{
		return Home;
	}

	IEditor* PluginContext::Editor() const
	{
		return Host;
	}

	Ref<Job> PluginContext::Start(JobDesc job)
	{
		job.Plugins.push_back(Plugin);
		return Jobs::Start(std::move(job));
	}

	void PluginModule::Unload() { }
}
