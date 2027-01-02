#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/System/Environment.hpp"

using namespace IzEngine;

class Retired : public testing::Test
{
protected:
	const std::filesystem::path Home = std::filesystem::temp_directory_path() / "IzEngine.Tests.Retired";
	const std::filesystem::path Bin = Home / "Bin";

	void SetUp() override
	{
		std::filesystem::remove_all(Home);
		std::filesystem::create_directories(Bin / "folder.dll");
		for (const auto& file : { Bin / "old.dll", Bin / "older.dll", Bin / "client.dll", Home / "game.dll" })
			std::ofstream(file) << "file";
	}

	void TearDown() override
	{
		std::filesystem::remove_all(Home);
	}
};

TEST_F(Retired, OnlyWhatIsNamedGoes)
{
	Environment::Retire(Bin, "old.dll|never-there.dll|older.dll");
	EXPECT_FALSE(std::filesystem::exists(Bin / "old.dll"));
	EXPECT_FALSE(std::filesystem::exists(Bin / "older.dll"));
	EXPECT_TRUE(std::filesystem::exists(Bin / "client.dll"));
	EXPECT_TRUE(std::filesystem::exists(Home / "game.dll"));
}

TEST_F(Retired, NothingOutsideTheFolderAndNoFolderGoes)
{
	Environment::Retire(Bin, "");
	Environment::Retire(Bin, "../game.dll|..|.|folder.dll||" + (Home / "game.dll").string());
	EXPECT_TRUE(std::filesystem::exists(Home / "game.dll"));
	EXPECT_TRUE(std::filesystem::exists(Bin / "folder.dll"));
	EXPECT_TRUE(std::filesystem::exists(Bin / "client.dll"));
}

TEST_F(Retired, WhatMovedComesAlongOnce)
{
	std::ofstream(Bin / "older.dll") << "newer file";
	Environment::Move(Home, Bin, "game.dll|never-there.dll");
	EXPECT_FALSE(std::filesystem::exists(Home / "game.dll"));
	EXPECT_EQ(std::filesystem::file_size(Bin / "game.dll"), 4u);

	std::ofstream(Home / "older.dll") << "old";
	Environment::Move(Home, Bin, "older.dll");
	EXPECT_FALSE(std::filesystem::exists(Home / "older.dll"));
	EXPECT_EQ(std::filesystem::file_size(Bin / "older.dll"), 10u);
}

TEST_F(Retired, WhatIsInUseGoesTheNextTime)
{
	{
		const std::ifstream used(Bin / "old.dll");
		Environment::Retire(Bin, "old.dll|older.dll");
		EXPECT_TRUE(std::filesystem::exists(Bin / "old.dll"));
		EXPECT_FALSE(std::filesystem::exists(Bin / "older.dll"));
	}
	Environment::Retire(Bin, "old.dll|older.dll");
	EXPECT_FALSE(std::filesystem::exists(Bin / "old.dll"));
}
