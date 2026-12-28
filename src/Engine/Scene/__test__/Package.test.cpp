#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/AssetFile.hpp"
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Core/IO/Zip.hpp"
#include "Engine/Scene/Package.hpp"

using namespace IzEngine;
using namespace IzEngine::World;
using nlohmann::json;

template <typename T>
static Ref<T> Again(const T& asset)
{
	std::string error;
	const std::vector<uint8_t> bytes = Assets::AssetFile::Write(asset);
	const Ref<Assets::Asset> read = Assets::AssetFile::Read(bytes, error);
	EXPECT_TRUE(read) << error;

	// Whatever is written of the copy is the same again.
	EXPECT_EQ(Assets::AssetFile::Write(*read), bytes);
	return std::dynamic_pointer_cast<T>(read);
}

static Ref<Assets::Texture> Checker(const std::string& id)
{
	const Ref<Assets::Texture> texture = Assets::Texture::Create();
	texture->Id = id;
	texture->Width = texture->Height = 2;
	texture->Data.assign(16, 0x7F);
	return texture;
}

// Each property is given another value than it comes with, so none can be forgotten.
TEST(AssetFile, KeepsEveryPropertyOfAMaterial)
{
	const Ref<Assets::Material> material = Assets::Material::Create();
	material->Id = "m";
	for (const Property& property : Assets::Material::Describe())
	{
		void* at = property.Access(material.get());
		json value = Properties::Read(property, material.get());
		if (value.is_boolean())
			value = !value.get<bool>();
		else if (value.is_number_integer())
			value = value.get<int>() + 1;
		else if (value.is_number())
			value = property.Max > property.Min ? property.Min + (property.Max - property.Min) * 0.3f : 0.3f;
		else if (value.is_array())
		{
			for (json& number : value)
				number = number.is_number() ? json(number.get<float>() * 0.5f + 0.1f) : number;
		}
		else if (property.Type == PropertyType::Asset || property.Type == PropertyType::String)
		{
			*static_cast<std::string*>(at) = "asset of " + property.Name;
			continue;
		}
		Properties::Write(property, material.get(), value);
	}
	material->Shader = { "Glow", { { "Speed", 2.0 } } };
	material->Frames = { "a", "b" };
	material->LayerMaps[2] = "layer";
	material->LayerScales[3] = vec2(5.0f, 6.0f);
	material->LightMapScale = vec2(7.0f);

	const Ref<Assets::Material> read = Again(*material);
	EXPECT_EQ(Properties::ReadAll(Assets::Material::Describe(), read.get()),
		Properties::ReadAll(Assets::Material::Describe(), material.get()));
	EXPECT_EQ(read->Shader, material->Shader);
	EXPECT_EQ(read->Frames, material->Frames);
	EXPECT_EQ(read->LayerMaps[2], "layer");
	EXPECT_EQ(read->LayerScales[3], vec2(5.0f, 6.0f));
	EXPECT_EQ(read->LightMapScale, vec2(7.0f));
}

TEST(AssetFile, KeepsAMeshThatMoves)
{
	const Ref<Assets::Mesh> mesh = Assets::Shapes::Cube("cube", 2.0f, "stone");
	mesh->Skin.resize(mesh->Vertices.size());
	mesh->Nodes = { { "Root", -1 }, { "Arm", 0, { vec3(1.0f) } } };
	mesh->Animations = { { "Wave", 2.0f, false,
		{ { 1, Assets::Track::Rotation, true, { 0.0f, 1.0f }, { vec4(1.0f), vec4(2.0f) } } } } };
	mesh->Parts[0].Solid = false;

	const Ref<Assets::Mesh> read = Again(*mesh);
	EXPECT_EQ(read->Vertices.size(), 24u);
	EXPECT_EQ(read->Parts[0].Material, "stone");
	EXPECT_FALSE(read->Parts[0].Solid);
	EXPECT_EQ(read->Nodes[1].Name, "Arm");
	EXPECT_EQ(read->Animations[0].Channels[0].Values[1], vec4(2.0f));
	EXPECT_EQ(read->Box.Max, mesh->Box.Max);
}

TEST(AssetFile, RefusesWhatIsDamaged)
{
	const std::vector<uint8_t> good = Assets::AssetFile::Write(*Assets::Shapes::Cube("cube"));
	std::string error;
	for (size_t size = 0; size < good.size(); size += 7)
		EXPECT_FALSE(Assets::AssetFile::Read(std::span(good).first(size), error));

	std::vector<uint8_t> longer = good;
	std::memset(longer.data() + 4, 0xFF, 8);
	EXPECT_FALSE(Assets::AssetFile::Read(longer, error));
	longer = good;
	longer[0]++;
	EXPECT_FALSE(Assets::AssetFile::Read(longer, error));
	EXPECT_TRUE(error.contains("version"));
}

struct PackageTest : testing::Test
{
	const std::filesystem::path Home = std::filesystem::temp_directory_path() / "IzEngine.Package";
	const std::filesystem::path File = Home / "Game.izpack";
	JobContext Context;
	PackageDesc Desc;

	void SetUp() override
	{
		std::filesystem::remove_all(Home);
		std::filesystem::create_directories(Home);

		const Ref<Scene> level = CreateRef<Scene>();
		level->Sources = { { "s1", "gltf", "C:/somewhere.glb" } };
		level->Library.Add(Checker("s1/picture"));
		level->Library.Add(Checker("s1/unused"));
		const Ref<Assets::Material> stone = Assets::Material::Create();
		stone->Id = "s1/stone";
		stone->ColorMap = "s1/picture";
		level->Library.Add(stone);
		level->Library.Add(Assets::Shapes::Cube("s1/cube", 1.0f, "s1/stone"));
		const Ref<Assets::Sound> bell = Assets::Sound::Create();
		bell->Id = "s1/bell";
		bell->Data = { 1, 2, 3 };
		level->Library.Add(bell);
		level->Create("Box").Add<MeshComponent>()->Mesh = "s1/cube";
		Desc.Scenes[""] = level;

		const Ref<Scene> prefab = CreateRef<Scene>();
		prefab->Library.Add(Assets::Shapes::Sphere("prefab/ball/mesh"));
		prefab->Create("Ball").Add<MeshComponent>()->Mesh = "prefab/ball/mesh";
		Desc.Scenes["Props/ball"] = prefab;
		Desc.Info = { { "Title", "Test" } };
	}

	void TearDown() override
	{
		std::filesystem::remove_all(Home);
	}

	using Ids = std::vector<std::string>;

	static Ids Sorted(const Scene& scene)
	{
		Ids ids = scene.Library.Ids();
		std::ranges::sort(ids);
		return ids;
	}
};

TEST_F(PackageTest, HoldsWhatItsScenesUseAndNothingElse)
{
	Package::Write(File, Desc, Context);
	const Package package(File);
	EXPECT_EQ(package.Info()["Title"], "Test");
	EXPECT_EQ(package.Names(), (Ids{ "", "Props/ball" }));

	const Ref<Scene> level = package.Read("", Context);
	EXPECT_EQ(Sorted(*level), (Ids{ "s1/cube", "s1/picture", "s1/stone" }));
	EXPECT_EQ(level->FindByName("Box")->Get<MeshComponent>()->Mesh, "s1/cube");
	EXPECT_TRUE(level->Sources.empty());
	EXPECT_EQ(Sorted(*package.Read("Props/ball", Context)), Ids{ "prefab/ball/mesh" });
	EXPECT_THROW((void)package.Read("Nothing", Context), std::runtime_error);
}

TEST_F(PackageTest, TakesWholeKindsAlong)
{
	Desc.Kinds = { "Sound" };
	Package::Write(File, Desc, Context);
	EXPECT_TRUE(Package(File).Read("", Context)->Library.FindSound("s1/bell"));
}

TEST_F(PackageTest, RefusesOtherFiles)
{
	std::ofstream(File) << "nothing";
	EXPECT_THROW(Package{ File }, std::runtime_error);
	EXPECT_THROW(Package{ Home / "Missing.izpack" }, std::runtime_error);

	Package::Write(File, Desc, Context);
	ASSERT_TRUE(Zip::Remove(File, "assets/0"));
	EXPECT_THROW((void)Package(File).Read("", Context), std::runtime_error);
}
