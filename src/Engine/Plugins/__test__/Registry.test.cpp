#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Plugins/Common.hpp"

using namespace IzEngine;

class NamedImporter : public Importer
{
public:
	NamedImporter(std::string name, std::vector<std::string> extensions)
	{
		Name = std::move(name);
		Extensions = std::move(extensions);
	}

	void Import(const ImportRequest&, World::Scene&, JobContext&) override { }
};

TEST(Registry, WhatAPluginAddsGoesWithIt)
{
	const RegistryCounts before = Registry::CountAll();
	PluginContext first("First", {}, nullptr);
	PluginContext second("Second", {}, nullptr);

	first.Add(CreateScope<NamedImporter>("one", std::vector<std::string>{ ".one" }));
	second.Add(CreateScope<NamedImporter>("two", std::vector<std::string>{ ".two", ".three" }));
	first.Add(Command{ .Name = "first.go" });
	first.Add(MenuItem{ "Tools", "first.go" });
	EXPECT_EQ(Registry::Count<Importer>("First"), 1u);
	EXPECT_EQ(Registry::Count<Command>("First"), 1u);
	EXPECT_EQ(Registry::Count<Command>("Second"), 0u);
	ASSERT_TRUE(Registry::Find<Importer>("two"));
	EXPECT_EQ(Importer::For("C:/maps/a.THREE"), Registry::Find<Importer>("two"));
	EXPECT_EQ(Importer::For("C:/maps/three"), nullptr);
	EXPECT_TRUE(Registry::Find<Command>("first.go"));

	Registry::RemovePlugin("First");
	EXPECT_FALSE(Registry::Find<Importer>("one"));
	EXPECT_FALSE(Registry::Find<Command>("first.go"));
	EXPECT_TRUE(Registry::Find<Importer>("two"));
	Registry::RemovePlugin("Second");
	EXPECT_EQ(Registry::CountAll(), before);
}

struct Weapon
{
	std::string Name;
	int Damage = 0;
};

TEST(Registry, AnyClassCanBeAKind)
{
	PluginContext plugin("Weapons", {}, nullptr);
	plugin.Add(Weapon{ "knife", 40 });
	plugin.Add(Weapon{ "rocket", 100 });
	ASSERT_EQ(Registry::Count<Weapon>("Weapons"), 2u);
	EXPECT_EQ(Registry::Find<Weapon>("rocket")->Damage, 100);
	EXPECT_EQ((*Registry::All<Weapon>().begin()).Item->Name, "knife");
	Registry::RemovePlugin("Weapons");
	EXPECT_EQ(Registry::Find<Weapon>("knife"), nullptr);
}

TEST(Registry, TheNewestGoesFirst)
{
	struct Last
	{
		std::string Name;
		std::vector<std::string>* Gone = nullptr;

		~Last()
		{
			Gone->push_back(Name);
		}
	};
	struct Other : Last
	{
	};
	std::vector<std::string> gone;

	Registry::Add("Order", Scope<Last>(new Last{ "one", &gone }));
	Registry::Add("Order", Scope<Other>(new Other{ { "two", &gone } }));
	Registry::Add("Order", Scope<Last>(new Last{ "three", &gone }));
	Registry::RemovePlugin("Order");
	EXPECT_EQ(gone, (std::vector<std::string>{ "three", "two", "one" }));
}

TEST(Registry, APluginKnowsWhereItIs)
{
	const PluginContext context("Mine", "C:/plugins/mine", nullptr);
	EXPECT_EQ(context.Name(), "Mine");
	EXPECT_EQ(context.Folder(), "C:/plugins/mine");
	EXPECT_EQ(context.Editor(), nullptr);
}
