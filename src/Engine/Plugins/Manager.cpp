#include "Manager.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Core/System/DynamicLibrary.hpp"
#include "Engine/Core/System/System.hpp"
#ifdef BUILD_SCENE
	#include "Engine/Assets/ShaderPart.hpp"
#endif

namespace IzEngine
{
	using nlohmann::json;

	static PluginOptions Settings;
	static std::map<std::string, PluginRecord> Known;
	static std::vector<std::string> Loaded;

	constexpr const char* InfoSuffix = ".plugin.json";

	static std::string TextOf(const json& object, const char* key, const std::string& fallback = {})
	{
		const auto it = object.find(key);
		return it != object.end() && it->is_string() ? it->get<std::string>() : fallback;
	}

	bool PluginManager::ReadInfo(const std::filesystem::path& file, PluginInfo& info, std::string& error)
	{
		std::ifstream stream(file, std::ios::binary);
		const json object = json::parse(stream, nullptr, false);

		if (object.is_discarded() || !object.is_object())
		{
			error = "its description file is not readable";
			return false;
		}
		info.Name = TextOf(object, "Name");
		info.Label = TextOf(object, "Label", info.Name);
		info.Version = TextOf(object, "Version", "0");
		info.Description = TextOf(object, "Description");
		info.Author = TextOf(object, "Author");
		info.Module = TextOf(object, "Module", info.Name);

		if (!info.Module.ends_with(DynamicLibrary::Extension))
			info.Module += DynamicLibrary::Extension;
		if (const auto it = object.find("Interface"); it != object.end() && it->is_number_integer())
			info.Interface = it->get<int>();
		if (const auto it = object.find("Enabled"); it != object.end() && it->is_boolean())
			info.Enabled = it->get<bool>();

		info.EditorOnly = TextOf(object, "Kind", "Runtime") == "Editor";
		if (const auto it = object.find("Dependencies"); it != object.end() && it->is_array())
		{
			for (const json& item : *it)
			{
				if (item.is_object())
					info.Dependencies.push_back({ TextOf(item, "Name"), TextOf(item, "Version", "0") });
			}
		}
		if (info.Name.empty())
			error = "its description file gives no name";
		else if (std::filesystem::path(info.Module).has_parent_path())
			error = "its module is not in its own folder";
		else if (info.Interface == 0)
			error = "its description names no interface version";
		if (error.empty())
			return true;

		info.Interface = 0;
		return false;
	}

	int PluginManager::CompareVersions(const std::string& a, const std::string& b)
	{
		const auto numbers = [](const std::string& text)
		{
			std::vector<uint64_t> out(1, 0);
			for (const char c : text)
			{
				if (c == '.')
					out.push_back(0);
				else if (c >= '0' && c <= '9')
					out.back() = out.back() * 10 + static_cast<uint64_t>(c - '0');
				else
					break;
			}
			return out;
		};
		std::vector<uint64_t> left = numbers(a);
		std::vector<uint64_t> right = numbers(b);
		const size_t length = std::max(left.size(), right.size());

		left.resize(length);
		right.resize(length);
		return left < right ? -1 : left > right ? 1 : 0;
	}

	void PluginManager::Start(PluginOptions options)
	{
		Settings = std::move(options);
		Discover();
	}

	void PluginManager::Discover()
	{
		std::error_code ignored;
		for (const std::filesystem::path& folder : Settings.Folders)
		{
			std::vector<std::filesystem::path> files;
			for (auto it = std::filesystem::recursive_directory_iterator(folder, ignored);
				it != std::filesystem::recursive_directory_iterator(); it.increment(ignored))
			{
				if (it.depth() > 1)
					it.disable_recursion_pending();
				if (it->path().filename().string().ends_with(InfoSuffix))
					files.push_back(it->path());
			}
			std::ranges::sort(files);
			for (const std::filesystem::path& file : files)
			{
				PluginRecord record;
				record.Folder = file.parent_path();
				if (!ReadInfo(file, record.Info, record.Error))
				{
					record.State = PluginState::Failed;
					if (record.Info.Name.empty())
						record.Info.Name = record.Info.Label = file.filename().string();
				}
				const auto known = Known.find(record.Info.Name);
				if (known != Known.end() && known->second.State == PluginState::Loaded)
					continue;
				if (const auto it = Settings.Enabled.find(record.Info.Name); it != Settings.Enabled.end())
					record.Info.Enabled = it->second;
				if (known != Known.end())
					record.Loads = known->second.Loads;
				Known[record.Info.Name] = std::move(record);
			}
		}
	}

	void PluginManager::AddFolder(const std::filesystem::path& folder)
	{
		if (!std::ranges::contains(Settings.Folders, folder))
			Settings.Folders.push_back(folder);
		Discover();
	}

	// Unloads what came from there.
	void PluginManager::RemoveFolder(const std::filesystem::path& folder)
	{
		if (!std::erase(Settings.Folders, folder))
			return;

		std::vector<std::string> names;
		for (const auto& [name, record] : Known)
		{
			if (record.Folder.parent_path() == folder || record.Folder == folder)
				names.push_back(name);
		}
		for (const std::string& name : names)
		{
			Unload(name);
			Known.erase(name);
		}
	}

	void PluginManager::LoadAll()
	{
		std::vector<std::string> names;
		for (const auto& [name, record] : Known)
		{
			if (record.Info.Enabled && record.State != PluginState::Loaded
				&& !(record.Info.EditorOnly && !Settings.Editor))
				names.push_back(name);
		}
		for (const std::string& name : names)
			Load(name);
	}

	static bool Refuse(PluginRecord& record, std::string reason)
	{
		record.State = PluginState::Failed;
		record.Error = std::move(reason);
		Log::WriteLine(Channel::Error, "Plugin {} is off: {}", record.Info.Name, record.Error);
		return false;
	}

	static bool LoadCopy(PluginRecord& record, std::string& error)
	{
		const std::filesystem::path original = record.Folder / record.Info.Module;
		std::filesystem::path loaded = original;
		std::error_code code;

		if (!Settings.Cache.empty())
		{
			const std::filesystem::path folder =
				Settings.Cache / std::format("{}-{}-{}", record.Info.Name, System::ProcessId(), record.Loads);
			std::filesystem::create_directories(folder, code);
			loaded = folder / record.Info.Module;
			std::filesystem::copy_file(original, loaded, std::filesystem::copy_options::overwrite_existing, code);

			if (code)
			{
				error = std::format("{} could not be copied: {}", original.string(), code.message());
				return false;
			}
			const std::filesystem::path symbols = std::filesystem::path(original).replace_extension(".pdb");
			std::error_code ignored;

			std::filesystem::copy_file(symbols, folder / symbols.filename(),
				std::filesystem::copy_options::overwrite_existing, ignored);
			record.Copy = loaded;
		}
		else if (!std::filesystem::exists(original, code))
		{
			error = std::format("{} is not there", original.string());
			return false;
		}
		record.Handle = DynamicLibrary::Load(loaded, record.Folder, error);
		return record.Handle != nullptr;
	}

	static void ReleaseLibrary(PluginRecord& record)
	{
		if (record.Handle)
			DynamicLibrary::Free(record.Handle);

		record.Handle = nullptr;
		record.Module = nullptr;

		if (!record.Copy.empty())
		{
			std::error_code ignored;
			std::filesystem::remove_all(record.Copy.parent_path(), ignored);
			record.Copy.clear();
		}
	}

	static bool CallLoad(PluginModule* module, PluginContext& context, std::string& error)
	{
		try
		{
			return module->Load(context, error);
		}
		catch (const std::exception& e)
		{
			error = e.what();
		}
		catch (...)
		{
			error = "an unknown error while loading";
		}
		return false;
	}

	static bool LoadOne(const std::string& name, std::vector<std::string>& chain);

	static bool LoadDependencies(PluginRecord& record, std::vector<std::string>& chain)
	{
		for (const PluginDependency& dependency : record.Info.Dependencies)
		{
			if (std::ranges::contains(chain, dependency.Name))
			{
				std::string circle;
				for (const std::string& link : chain)
					circle += link + " -> ";
				return Refuse(record, std::format("a circle of dependencies: {}{}", circle, dependency.Name));
			}
			const auto it = Known.find(dependency.Name);
			if (it == Known.end())
				return Refuse(record, std::format("it needs {}, which is not installed", dependency.Name));
			if (PluginManager::CompareVersions(it->second.Info.Version, dependency.Version) < 0)
				return Refuse(record,
					std::format("it needs {} {} or newer, and {} is installed", dependency.Name, dependency.Version,
						it->second.Info.Version));
			if (it->second.State != PluginState::Loaded && !LoadOne(dependency.Name, chain))
				return Refuse(record, std::format("it needs {}, which is off: {}", dependency.Name, it->second.Error));
		}
		return true;
	}

	static bool LoadOne(const std::string& name, std::vector<std::string>& chain)
	{
		const auto it = Known.find(name);
		if (it == Known.end())
			return false;

		PluginRecord& record = it->second;
		if (record.State == PluginState::Loaded)
			return true;
		if (record.State == PluginState::Failed && record.Info.Interface == 0)
			return Refuse(record, record.Error);
		if (record.Info.Interface != PluginInterface)
			return Refuse(record,
				std::format("it was made for plugin interface {}, and this engine has {}", record.Info.Interface,
					PluginInterface));
		if (record.Info.EditorOnly && !Settings.Editor)
			return Refuse(record, "it works in the Editor only");

		chain.push_back(name);
		const bool ready = LoadDependencies(record, chain);
		chain.pop_back();
		if (!ready)
			return false;

		std::string error;
		record.Loads++;
		if (!LoadCopy(record, error))
		{
			ReleaseLibrary(record);
			return Refuse(record, error);
		}
		const auto query =
			reinterpret_cast<void (*)(PluginAbi*)>(DynamicLibrary::Symbol(record.Handle, "IzPluginQuery"));
		const auto create =
			reinterpret_cast<PluginModule* (*)()>(DynamicLibrary::Symbol(record.Handle, "IzPluginCreate"));
		const auto destroy =
			reinterpret_cast<void (*)(PluginModule*)>(DynamicLibrary::Symbol(record.Handle, "IzPluginDestroy"));

		if (!query || !create || !destroy)
		{
			ReleaseLibrary(record);
			return Refuse(record, "its DLL is not a plugin of this engine");
		}
		PluginAbi abi;
		query(&abi);
		const PluginAbi mine;
		if (abi.Interface != mine.Interface || abi.IteratorDebug != mine.IteratorDebug
			|| abi.SceneSize != mine.SceneSize || abi.Compiler / 100 != mine.Compiler / 100)
		{
			ReleaseLibrary(record);
			return Refuse(record, "it was built against another version or configuration of the engine");
		}
		record.Module = create();
		PluginContext context(name, record.Folder, Settings.Editor);
		if (!CallLoad(record.Module, context, error))
		{
			Jobs::StopPlugin(name);
			Registry::RemovePlugin(name);
			destroy(record.Module);
			ReleaseLibrary(record);
			return Refuse(record, error.empty() ? "it would not load" : error);
		}
#ifdef BUILD_SCENE
		Assets::ShaderParts::Load(name, record.Folder / "Shaders");
#endif
		record.State = PluginState::Loaded;
		record.Error.clear();
		Loaded.push_back(name);
		Log::WriteLine(Channel::Info, "Plugin {} {} loaded", record.Info.Name, record.Info.Version);

		if (Settings.Arrived)
			Settings.Arrived(name);
		return true;
	}

	bool PluginManager::Load(const std::string& name)
	{
		std::vector<std::string> chain;
		return LoadOne(name, chain);
	}

	static std::vector<std::string> DependentsOf(const std::string& name)
	{
		std::vector<std::string> out;
		for (const std::string& other : Loaded)
		{
			if (std::ranges::any_of(Known[other].Info.Dependencies,
					[&](const PluginDependency& dependency) { return dependency.Name == name; }))
				out.push_back(other);
		}
		return out;
	}

	bool PluginManager::Unload(const std::string& name)
	{
		const auto it = Known.find(name);
		if (it == Known.end() || it->second.State != PluginState::Loaded)
			return false;

		for (const std::string& dependent : DependentsOf(name))
			Unload(dependent);

		PluginRecord& record = it->second;

		// Order matters: stop its threads, let holders drop what is its, take back its registrations, then its code.
		Jobs::StopPlugin(name);
		if (Settings.Leaving)
			Settings.Leaving(name);

#ifdef BUILD_SCENE
		Assets::ShaderParts::Unload(name);
#endif
		Registry::RemovePlugin(name);
		record.Module->Unload();

		const auto destroy =
			reinterpret_cast<void (*)(PluginModule*)>(DynamicLibrary::Symbol(record.Handle, "IzPluginDestroy"));
		destroy(record.Module);
		ReleaseLibrary(record);
		record.State = PluginState::Off;
		std::erase(Loaded, name);
		Log::WriteLine(Channel::Info, "Plugin {} unloaded", name);
		return true;
	}

	bool PluginManager::Reload(const std::string& name)
	{
		std::vector<std::string> back;
		std::vector<std::string> pending = { name };

		for (size_t i = 0; i < pending.size(); i++)
		{
			for (const std::string& dependent : DependentsOf(pending[i]))
			{
				if (!std::ranges::contains(pending, dependent))
					pending.push_back(dependent);
			}
		}
		for (const std::string& loaded : Loaded)
		{
			if (std::ranges::contains(pending, loaded))
				back.push_back(loaded);
		}
		Unload(name);
		Discover();

		bool good = Load(name);
		for (const std::string& dependent : back)
			good &= Load(dependent);
		return good;
	}

	void PluginManager::UnloadAll()
	{
		while (!Loaded.empty())
			Unload(std::string(Loaded.back()));
	}

	void PluginManager::Stop()
	{
		UnloadAll();
		Known.clear();
		Settings = {};
	}

	void PluginManager::SetEnabled(const std::string& name, bool enabled)
	{
		Settings.Enabled[name] = enabled;
		const auto it = Known.find(name);
		if (it == Known.end())
			return;

		it->second.Info.Enabled = enabled;
		if (enabled)
			Load(name);
		else if (it->second.State == PluginState::Loaded)
			Unload(name);
		else
			it->second.State = PluginState::Off;
	}

	const PluginRecord* PluginManager::Find(const std::string& name)
	{
		const auto it = Known.find(name);
		return it != Known.end() ? &it->second : nullptr;
	}

	std::vector<const PluginRecord*> PluginManager::All()
	{
		std::vector<const PluginRecord*> all;
		for (const auto& [name, record] : Known)
			all.push_back(&record);
		return all;
	}

	const std::vector<std::string>& PluginManager::Order()
	{
		return Loaded;
	}
}
