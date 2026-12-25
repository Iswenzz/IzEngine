#include "Registry.hpp"

namespace IzEngine
{
	// By name: the type itself may be a plugin's, and gone with its DLL.
	static std::map<std::string, std::vector<RegistryEntry>, std::less<>>& Lists()
	{
		static std::map<std::string, std::vector<RegistryEntry>, std::less<>> lists;
		return lists;
	}

	std::vector<RegistryEntry>& Registry::List(const std::type_info& kind)
	{
		const std::string_view name = kind.name();
		const auto it = Lists().find(name);
		return it != Lists().end() ? it->second : Lists()[std::string(name)];
	}

	void Registry::Keep(const std::type_info& kind, const std::string& plugin, Ref<void> item)
	{
		static uint64_t added = 0;
		List(kind).push_back({ plugin, std::move(item), added++ });
	}

	RegistryCounts Registry::Count(const std::string& plugin)
	{
		RegistryCounts counts;
		for (const auto& [kind, list] : Lists())
		{
			if (const auto count = std::ranges::count(list, plugin, &RegistryEntry::Plugin))
				counts[kind] = static_cast<size_t>(count);
		}
		return counts;
	}

	RegistryCounts Registry::CountAll()
	{
		RegistryCounts counts;
		for (const auto& [kind, list] : Lists())
		{
			if (!list.empty())
				counts[kind] = list.size();
		}
		return counts;
	}

	// Newest first, since a later one may use an earlier one.
	void Registry::RemovePlugin(const std::string& plugin)
	{
		std::vector<RegistryEntry> leaving;
		for (auto& [kind, list] : Lists())
		{
			const auto rest = std::ranges::stable_partition(list,
				[&](const RegistryEntry& entry) { return entry.Plugin != plugin; });
			std::ranges::move(rest, std::back_inserter(leaving));
			list.erase(rest.begin(), rest.end());
		}
		std::ranges::sort(leaving, {}, &RegistryEntry::Order);
		while (!leaving.empty())
			leaving.pop_back();
	}
}
