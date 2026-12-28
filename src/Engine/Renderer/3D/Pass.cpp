#include "Pass.hpp"

#include "Passes/Passes.hpp"

#include "Engine/Core/Base/Log.hpp"
#include "Engine/Plugins/Registry.hpp"

namespace IzEngine::Render
{
	bool Pass::Wanted(Frame&)
	{
		return true;
	}

	// What it will draw with, so that it can be compiled before it is needed.
	void Pass::Programs(Frame&, std::vector<RHI::ProgramDesc>&) { }

	std::vector<Scope<Pass>>::iterator PassList::At(const std::string& name)
	{
		const auto it = std::ranges::find_if(Passes, [&](const Scope<Pass>& pass) { return pass->Name == name; });
		if (it == Passes.end())
			Log::WriteLine(Channel::Warning, "There is no pass {} in this pipeline", name);
		return it;
	}

	void PassList::Add(Scope<Pass> pass)
	{
		if (pass)
			Passes.push_back(std::move(pass));
	}

	// One of the engine's passes, by its name.
	void PassList::Add(const std::string& own)
	{
		Add(Pipelines::Make(own));
	}

	bool PassList::Before(const std::string& name, Scope<Pass> pass)
	{
		const auto it = At(name);
		if (it == Passes.end() || !pass)
			return false;

		Passes.insert(it, std::move(pass));
		return true;
	}

	bool PassList::After(const std::string& name, Scope<Pass> pass)
	{
		const auto it = At(name);
		if (it == Passes.end() || !pass)
			return false;

		Passes.insert(it + 1, std::move(pass));
		return true;
	}

	// The new one goes by the old one's name, so that whoever looks for its place finds it.
	bool PassList::Replace(const std::string& name, Scope<Pass> pass)
	{
		const auto it = At(name);
		if (it == Passes.end() || !pass)
			return false;

		pass->Name = name;
		*it = std::move(pass);
		return true;
	}

	bool PassList::Remove(const std::string& name)
	{
		const auto it = At(name);
		if (it == Passes.end())
			return false;

		Passes.erase(it);
		return true;
	}

	Pass* PassList::Find(const std::string& name) const
	{
		const auto it = std::ranges::find_if(Passes, [&](const Scope<Pass>& pass) { return pass->Name == name; });
		return it != Passes.end() ? it->get() : nullptr;
	}

	static std::vector<PassType> OwnPasses()
	{
		std::vector<PassType> all;
		for (const std::span<const PassType> some : { LightPasses(), SurfacePasses(), PostPasses(), OverlayPasses() })
			all.insert(all.end(), some.begin(), some.end());
		return all;
	}

	static void AddAll(PassList& list, std::initializer_list<const char*> names)
	{
		for (const char* name : names)
			list.Add(name);
	}

	static void AddOwn()
	{
		static bool added = false;
		if (std::exchange(added, true))
			return;

		Registry::Add("",
			Pipeline{ .Name = Pipelines::Usual,
				.Help = "Real light on real materials, worked out once for each pixel",
				.Build = [](PassList& list)
				{
					AddAll(list,
						{ "Sun shadows", "Lamp shadows", "Sort lights", "Surfaces", "Keep depth", "Decals", "Occlusion",
							"Lighting", "Sky", "Water", "Transparent", "Collision", "Smoothing", "Exposure", "Bloom",
							"Tone", "Effects", "Edges", "Overlays" });
				} });
		Registry::Add("",
			Pipeline{ .Name = "Forward",
				.Help = "Lights every mesh as it is drawn: little memory, and nothing between its light and the screen",
				.Build = [](PassList& list)
				{
					AddAll(list,
						{ "Sun shadows", "Lamp shadows", "Sort lights", "Lit surfaces", "Keep depth", "Sky", "Water",
							"Transparent", "Collision", "Exposure", "Bloom", "Tone", "Effects", "Edges", "Overlays" });
				} });
		Registry::Add("",
			Pipeline{ .Name = "Inspect",
				.Help = "One thing at a time of what the surfaces are made of",
				.Build = [](PassList& list)
				{ AddAll(list, { "Surfaces", "Keep depth", "Decals", "Occlusion", "Inspect", "Overlays" }); },
				.Hidden = true });
		Registry::Add("",
			Pipeline{ .Name = "Wireframe",
				.Help = "The edges of every triangle",
				.Build = [](PassList& list) { AddAll(list, { "Wireframe", "Overlays" }); },
				.Hidden = true });
	}

	// The newest of that name, so a plugin's stands in for the engine's.
	const Pipeline* Pipelines::Find(const std::string& name)
	{
		AddOwn();
		const Pipeline* found = nullptr;
		for (const Registered<Pipeline>& entry : Registry::All<Pipeline>())
		{
			if (entry.Item->Name == name)
				found = entry.Item;
		}
		return found;
	}

	std::vector<std::string> Pipelines::Names()
	{
		AddOwn();
		std::vector<std::string> names;
		for (const Registered<Pipeline>& entry : Registry::All<Pipeline>())
		{
			if (!entry.Item->Hidden && !std::ranges::contains(names, entry.Item->Name))
				names.push_back(entry.Item->Name);
		}
		return names;
	}

	Scope<Pass> Pipelines::Make(const std::string& pass)
	{
		for (const PassType& type : OwnPasses())
		{
			if (pass == type.Name)
			{
				Scope<Pass> made = type.Make();
				made->Name = type.Name;
				return made;
			}
		}
		Log::WriteLine(Channel::Error, "The engine has no pass {}", pass);
		return nullptr;
	}

	std::vector<std::string> Pipelines::PassNames()
	{
		std::vector<std::string> names;
		for (const PassType& type : OwnPasses())
			names.emplace_back(type.Name);
		return names;
	}
}
