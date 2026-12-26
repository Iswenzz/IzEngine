#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Plugins/Common.hpp"
#include "Engine/Plugins/Manager.hpp"
#include "Engine/Scene/Component.hpp"

using namespace IzEngine;

#ifdef TEST_PLUGINS

class PluginTest : public testing::Test
{
protected:
	RegistryCounts Before;

	void SetUp() override
	{
		// The built-in types are registered when they are first asked for.
		World::ComponentTypes::All();
		Before = Registry::CountAll();
		PluginOptions options;
		options.Folders = { TEST_PLUGINS };
		options.Cache = std::filesystem::temp_directory_path() / "IzEngine.Tests.Plugins";
		PluginManager::Start(std::move(options));
	}

	void TearDown() override
	{
		PluginManager::Stop();
		EXPECT_EQ(Registry::CountAll(), Before);
		EXPECT_FALSE(Jobs::IsBusy());
	}

	static void ExpectOff(const std::string& name, const std::string& reason)
	{
		const PluginRecord* record = PluginManager::Find(name);
		ASSERT_TRUE(record) << name;
		EXPECT_EQ(record->State, PluginState::Failed) << name;
		EXPECT_NE(record->Error.find(reason), std::string::npos) << name << ": " << record->Error;
		EXPECT_EQ(record->Handle, nullptr) << name;
		EXPECT_EQ(Registry::Count(name), RegistryCounts()) << name;
	}
};

TEST_F(PluginTest, BrokenPluginsAreOffWithAReasonAndTheOthersRun)
{
	PluginManager::LoadAll();
	ExpectOff("Throws", "the sample threw while loading");
	ExpectOff("Refuses", "the sample does not want to");
	ExpectOff("Stranger", "not a plugin of this engine");
	ExpectOff("OtherAbi", "built against another version");
	ExpectOff("WrongInterface", std::format("made for plugin interface 999, and this engine has {}", PluginInterface));
	ExpectOff("NoInterface", "names no interface version");
	ExpectOff("MissingModule", "Sample.MissingModule");
	ExpectOff("Escapes", "not in its own folder");
	ExpectOff("MissingDependency", "it needs Nowhere, which is not installed");
	ExpectOff("OldDependency", "it needs Good 9.0 or newer, and 1.2 is installed");
	ExpectOff("NeedsBroken", "it needs Throws, which is off: the sample threw while loading");
	ExpectOff("Garbage.plugin.json", "not readable");

	for (const char* name : { "CircleA", "CircleB", "CircleC" })
		ExpectOff(name, "a circle of dependencies: CircleC -> CircleA -> CircleB -> CircleC");

	for (const char* name : { "Good", "Dependent" })
	{
		EXPECT_EQ(PluginManager::Find(name)->State, PluginState::Loaded) << PluginManager::Find(name)->Error;
		const RegistryCounts counts = Registry::Count(name);
		EXPECT_EQ(counts.size(), 12u) << name;
		for (const auto& [kind, count] : counts)
			EXPECT_EQ(count, 1u) << name << ": " << kind;
	}
	EXPECT_EQ(PluginManager::Order(), (std::vector<std::string>{ "Good", "Dependent" }));
	EXPECT_TRUE(Registry::Find<Importer>("sample.Good"));
}

TEST_F(PluginTest, WhatDependsOnAPluginGoesAndComesWithIt)
{
	ASSERT_TRUE(PluginManager::Load("Dependent"));
	EXPECT_EQ(PluginManager::Order().size(), 2u);
	ASSERT_TRUE(PluginManager::Reload("Good"));
	EXPECT_EQ(PluginManager::Order(), (std::vector<std::string>{ "Good", "Dependent" }));
	ASSERT_TRUE(PluginManager::Unload("Good"));
	EXPECT_TRUE(PluginManager::Order().empty());
	EXPECT_EQ(Registry::CountAll(), Before);
	EXPECT_FALSE(PluginManager::Unload("Good"));
	EXPECT_FALSE(PluginManager::Load("Nobody"));
}

TEST_F(PluginTest, UnloadingStopsWhatAPluginStarted)
{
	ASSERT_TRUE(PluginManager::Load("Good"));
	World::Scene scene;
	Importer* importer = Registry::Find<Importer>("sample.Good");
	const ImportRequest request = { .Path = "forever" };
	const Ref<Job> job = Jobs::Start({ .Name = "Endless",
		.Plugins = { "Good", "Another" },
		.Work = [&](JobContext& context) { importer->Import(request, scene, context); } });

	while (job->State() != JobState::Running)
		Jobs::Pump();

	ASSERT_TRUE(PluginManager::Unload("Good"));
	EXPECT_EQ(job->State(), JobState::Cancelled);
}

TEST_F(PluginTest, SwitchingAPluginOffAndOn)
{
	PluginManager::SetEnabled("Good", false);
	EXPECT_EQ(PluginManager::Find("Good")->State, PluginState::Off);
	PluginManager::LoadAll();
	EXPECT_EQ(PluginManager::Find("Good")->State, PluginState::Loaded) << "Dependent wants it";
	PluginManager::SetEnabled("Good", false);
	EXPECT_EQ(PluginManager::Find("Good")->State, PluginState::Off);
	EXPECT_EQ(PluginManager::Find("Dependent")->State, PluginState::Off);
	PluginManager::SetEnabled("Good", true);
	EXPECT_EQ(PluginManager::Find("Good")->State, PluginState::Loaded);
}

#endif

TEST(PluginManager, VersionsCompareNumberByNumber)
{
	EXPECT_EQ(PluginManager::CompareVersions("1.2", "1.2.0"), 0);
	EXPECT_LT(PluginManager::CompareVersions("1.9", "1.10"), 0);
	EXPECT_GT(PluginManager::CompareVersions("2", "1.99.99"), 0);
	EXPECT_LT(PluginManager::CompareVersions("", "0.1"), 0);
	EXPECT_EQ(PluginManager::CompareVersions("1.0-beta", "1.0"), 0);
}
