#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Library.hpp"
#include "Engine/Assets/Shapes.hpp"

using namespace IzEngine::Assets;
using IzEngine::RHI::Format;

TEST(Asset, BrokenMeshesAreRefused)
{
	const std::vector<std::pair<const char*, std::function<void(Mesh&)>>> faults = {
		{ "index past the vertices", [](Mesh& mesh) { mesh.Indices[4] = 1u << 30; } },
		{ "index before its part",
			[](Mesh& mesh)
			{
				mesh.Parts[0].FirstVertex = 1;
				mesh.Parts[0].VertexCount--;
			} },
		{ "part past the indices", [](Mesh& mesh) { mesh.Parts[0].FirstIndex = UINT32_MAX - 2; } },
		{ "half a triangle", [](Mesh& mesh) { mesh.Parts[0].IndexCount--; } },
		{ "part past the vertices", [](Mesh& mesh) { mesh.Parts[0].VertexCount = UINT32_MAX; } },
		{ "missing node", [](Mesh& mesh) { mesh.Parts[0].Node = 0; } },
		{ "node -2", [](Mesh& mesh) { mesh.Parts[0].Node = -2; } },
		{ "skinned without a skin", [](Mesh& mesh) { mesh.Parts[0].Skinned = true; } },
		{ "short skin", [](Mesh& mesh) { mesh.Skin.resize(1); } },
		{ "weight on a missing node",
			[](Mesh& mesh)
			{
				mesh.Skin.resize(mesh.Vertices.size());
				mesh.Skin[3].Weights[0] = 1.0f;
			} },
		{ "node above itself", [](Mesh& mesh) { mesh.Nodes.push_back({ .Parent = 0 }); } },
		{ "channel of a missing node", [](Mesh& mesh)
			{ mesh.Animations.push_back({ .Channels = { { .Node = 1, .Times = { 0 }, .Values = { vec4(0) } } } }); } },
		{ "keys in disorder",
			[](Mesh& mesh)
			{
				mesh.Nodes.push_back({});
				mesh.Animations.push_back({ .Channels = { { .Times = { 1, 0 }, .Values = { vec4(0), vec4(0) } } } });
			} },
		{ "endless animation", [](Mesh& mesh) { mesh.Animations.push_back({ .Duration = NAN }); } },
	};
	std::string error;

	EXPECT_TRUE(Shapes::Cube("cube")->Validate(error)) << error;
	for (const auto& [name, damage] : faults)
	{
		const Ref<Mesh> mesh = Shapes::Cube("cube");
		damage(*mesh);
		error.clear();
		EXPECT_FALSE(mesh->Validate(error)) << name;
		EXPECT_FALSE(error.empty()) << name;
	}
}

TEST(Asset, BrokenTexturesAreRefused)
{
	const auto make = [](Format format, uint32_t width, uint32_t height, uint32_t mips, size_t bytes)
	{
		const Ref<Texture> texture = Texture::Create();
		texture->Format = format;
		texture->Width = width;
		texture->Height = height;
		texture->Mips = mips;
		texture->Data.resize(bytes);
		return texture;
	};
	std::string error;

	EXPECT_TRUE(make(Format::RGBA8, 4, 2, 3, 32 + 8 + 4)->Validate(error)) << error;
	EXPECT_FALSE(make(Format::RGBA8, 4, 2, 3, 43)->Validate(error));
	EXPECT_FALSE(make(Format::RGBA8, 4, 2, 4, 100)->Validate(error));
	EXPECT_FALSE(make(Format::RGBA8, 0, 2, 1, 100)->Validate(error));
	EXPECT_FALSE(make(Format::RGBA8, 65536, 65536, 1, 100)->Validate(error));
	EXPECT_FALSE(make(Format::Unknown, 4, 4, 1, 100)->Validate(error));
	EXPECT_FALSE(make(static_cast<Format>(200), 4, 4, 1, 100)->Validate(error));
	EXPECT_TRUE(make(Format::BC7, 5, 5, 1, 64)->Validate(error)) << error;
	EXPECT_FALSE(make(Format::BC7, 5, 5, 1, 63)->Validate(error));
}

TEST(Asset, TheLibraryFindsByIdAndKind)
{
	Library library;
	library.Add(Shapes::Cube("a"));
	const uint32_t version = library.Version();
	const Ref<Material> material = Material::Create();

	material->Id = "b";
	library.Add(material);
	EXPECT_NE(library.Version(), version);
	EXPECT_TRUE(library.FindMesh("a"));
	EXPECT_FALSE(library.FindMaterial("a"));
	EXPECT_EQ(library.Ids("Material"), std::vector<std::string>{ "b" });
	EXPECT_GT(library.Bytes(), 24 * sizeof(Vertex));

	Library other;
	other.Add(Shapes::Sphere("c"));
	library.Merge(std::move(other));
	EXPECT_EQ(library.Count(), 3u);
	library.Remove("a");
	EXPECT_FALSE(library.Contains("a"));
	library.Add(Shapes::Cube("b"));
	EXPECT_TRUE(library.FindMaterial("b")) << "a mesh of the same name took its place";
	other.Add(Shapes::Cube("b"));
	library.Merge(std::move(other));
	EXPECT_TRUE(library.FindMaterial("b"));
}
