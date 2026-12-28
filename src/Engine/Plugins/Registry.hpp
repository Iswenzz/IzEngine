#pragma once
#include "Engine/Core/Common.hpp"

#include <typeinfo>

namespace IzEngine
{
	struct RegistryEntry
	{
		std::string Plugin;
		Ref<void> Item;
		uint64_t Order = 0;
	};

	template <typename T>
	struct Registered
	{
		const std::string& Plugin;
		T* Item = nullptr;
	};

	using RegistryCounts = std::map<std::string, size_t>;

	// What the engine, the program and its plugins have added, each kind in a list of its own. Any class can be a kind.
	// Main thread only.
	class API Registry
	{
	public:
		template <typename T>
		static T* Add(const std::string& plugin, Scope<T> item)
		{
			T* added = item.get();
			if (added)
				Keep(typeid(T), plugin, Ref<T>(std::move(item)));
			return added;
		}

		template <typename T>
		static T* Add(const std::string& plugin, T item)
		{
			return Add(plugin, CreateScope<T>(std::move(item)));
		}

		template <typename T>
		static auto All()
		{
			return List(typeid(T))
				| std::views::transform([](const RegistryEntry& entry)
					{ return Registered<T>{ entry.Plugin, static_cast<T*>(entry.Item.get()) }; });
		}

		template <typename T>
		static T* Find(const std::string& name)
		{
			for (const Registered<T>& entry : All<T>())
			{
				if (entry.Item->Name == name)
					return entry.Item;
			}
			return nullptr;
		}

		template <typename T>
		static size_t Count(const std::string& plugin)
		{
			return static_cast<size_t>(std::ranges::count(List(typeid(T)), plugin, &RegistryEntry::Plugin));
		}

		static RegistryCounts Count(const std::string& plugin);
		static RegistryCounts CountAll();
		static void RemovePlugin(const std::string& plugin);
		static uint32_t Version();

		template <typename T>
		static void Remove(const T* item)
		{
			Drop(typeid(T), item);
		}

	private:
		static std::vector<RegistryEntry>& List(const std::type_info& kind);
		static void Keep(const std::type_info& kind, const std::string& plugin, Ref<void> item);
		static void Drop(const std::type_info& kind, const void* item);
	};
}
