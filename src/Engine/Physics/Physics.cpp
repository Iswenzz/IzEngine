#include "Physics.hpp"

#include "Engine/Plugins/Registry.hpp"

#ifdef BUILD_JOLT
	#include "Engine/Backend/Jolt/Space.hpp"
#endif

namespace IzEngine::Physics
{
	static bool AddOwn()
	{
#ifdef BUILD_JOLT
		Registry::Add(std::string(),
			Solver{ .Name = "Jolt",
				.Help = "Jolt Physics, on several processor cores",
				.Build = JoltShape::Build,
				.Create = JoltSpace::Create });
#endif
		return true;
	}

	static auto All()
	{
		[[maybe_unused]] static const bool ready = AddOwn();
		return Registry::All<Solver>();
	}

	const Solver* Solvers::Find(const std::string& name)
	{
		const Solver* found = nullptr;
		for (const Registered<Solver>& solver : All())
		{
			if (name.empty() || solver.Item->Name == name)
				found = solver.Item;
		}
		return found;
	}

	std::vector<std::string> Solvers::Names()
	{
		std::vector<std::string> names;
		for (const Registered<Solver>& solver : All())
		{
			if (!std::ranges::contains(names, solver.Item->Name))
				names.push_back(solver.Item->Name);
		}
		return names;
	}
}
