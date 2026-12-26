#pragma once
#include "Registry.hpp"

#include "Engine/Core/System/Jobs.hpp"
#ifdef BUILD_SCENE
	#include "Engine/Scene/Scene.hpp"
#endif

namespace IzEngine
{
	class IEditor;

	// Raised whenever something a plugin compiles against changes shape.
	constexpr int PluginInterface = 2;

	struct PluginDependency
	{
		std::string Name;
		std::string Version; // The lowest version that will do, as in "1.2".
	};

	struct PluginInfo
	{
		std::string Name;
		std::string Label;
		std::string Version = "0";
		std::string Description;
		std::string Author;
		std::string Module;
		int Interface = 0;
		bool EditorOnly = false;
		bool Enabled = true;
		std::vector<PluginDependency> Dependencies;
	};

	// Add takes an object of a class derived from a kind, which names itself as Kind, or a plain struct.
	class API PluginContext
	{
	public:
		PluginContext(std::string plugin, std::filesystem::path folder, IEditor* editor);

		const std::string& Name() const;
		const std::filesystem::path& Folder() const;
		IEditor* Editor() const;
		Ref<Job> Start(JobDesc job);

		template <typename T>
		void Add(Scope<T> item)
		{
			Registry::Add<typename T::Kind>(Plugin, std::move(item));
		}

		template <typename T>
		void Add(T item)
		{
			Registry::Add<T>(Plugin, std::move(item));
		}

	private:
		std::string Plugin;
		std::filesystem::path Home;
		IEditor* Host = nullptr;
	};

	// Load returning false, with a reason, turns the plugin off and takes back what it registered;
	// all of that is already gone when Unload runs.
	class API PluginModule
	{
	public:
		virtual ~PluginModule() = default;
		virtual bool Load(PluginContext& context, std::string& error) = 0;
		virtual void Unload();
	};

	struct PluginAbi
	{
		int Interface = PluginInterface;
		uint32_t Compiler = COMPILER_VERSION;
		uint32_t IteratorDebug = COMPILER_CHECKED_CONTAINERS;
#ifdef BUILD_SCENE
		uint32_t SceneSize = sizeof(World::Scene);
#else
		uint32_t SceneSize = 0;
#endif
	};
}

// Written once, in one source file of the plugin.
#define IZ_PLUGIN(ModuleClass)                                             \
	extern "C" EXPORT void IzPluginQuery(IzEngine::PluginAbi* abi)         \
	{                                                                      \
		*abi = IzEngine::PluginAbi();                                      \
	}                                                                      \
	extern "C" EXPORT IzEngine::PluginModule* IzPluginCreate()             \
	{                                                                      \
		return new ModuleClass();                                          \
	}                                                                      \
	extern "C" EXPORT void IzPluginDestroy(IzEngine::PluginModule* module) \
	{                                                                      \
		delete module;                                                     \
	}
