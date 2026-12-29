#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Assets/Shapes.hpp"

using namespace IzEngine::Assets;

static void Check(const Mesh& mesh, bool closed)
{
	std::string error;
	ASSERT_TRUE(mesh.Validate(error)) << mesh.Name << ": " << error;
	float volume = 0.0f;
	for (size_t i = 0; i < mesh.Indices.size(); i += 3)
	{
		const Vertex& a = mesh.Vertices[mesh.Indices[i]];
		const Vertex& b = mesh.Vertices[mesh.Indices[i + 1]];
		const Vertex& c = mesh.Vertices[mesh.Indices[i + 2]];
		const vec3 face = glm::cross(b.Position - a.Position, c.Position - a.Position);

		volume += glm::dot(a.Position, face) / 6.0f;
		if (glm::length(face) > 1e-6f)
			EXPECT_GT(glm::dot(face, a.Normal + b.Normal + c.Normal), 0.0f) << mesh.Name << " triangle " << i / 3;
	}
	for (const Vertex& vertex : mesh.Vertices)
	{
		EXPECT_NEAR(glm::length(vertex.Normal), 1.0f, 1e-4f);
		EXPECT_TRUE(vertex.UV.x >= 0.0f && vertex.UV.x <= 1.0f && vertex.UV.y >= 0.0f && vertex.UV.y <= 1.0f);
	}
	if (closed)
		EXPECT_GT(volume, 0.0f) << mesh.Name;
}

TEST(Shapes, AreWholeAndFaceOutwards)
{
	const Ref<Mesh> cube = Shapes::Cube("cube", 2.0f, "stone");
	Check(*cube, true);
	EXPECT_EQ(cube->Box.Min, vec3(-1.0f));
	EXPECT_EQ(cube->Box.Max, vec3(1.0f));
	EXPECT_EQ(cube->Parts[0].Material, "stone");

	const Ref<Mesh> sphere = Shapes::Sphere("sphere", 0.5f, 32);
	Check(*sphere, true);
	EXPECT_NEAR(sphere->Box.Max.y, 0.5f, 1e-5f);
	Check(*Shapes::Plane("plane", 3.0f), false);

	const Ref<Mesh> cylinder = Shapes::Cylinder("cylinder", 2.0f);
	Check(*cylinder, true);
	EXPECT_EQ(cylinder->Box.Max.y, 1.0f);
	EXPECT_NEAR(cylinder->Box.Max.x, 1.0f, 1e-5f);

	const Ref<Mesh> ramp = Shapes::Ramp("ramp", 2.0f);
	Check(*ramp, true);
	EXPECT_EQ(ramp->Box.Min, vec3(-1.0f));
	EXPECT_EQ(ramp->Box.Max, vec3(1.0f));
}

TEST(Shapes, BoxesTransformAsTheirCornersDo)
{
	Bounds box;
	EXPECT_FALSE(BoundsMath::Valid(box));
	BoundsMath::Add(box, vec3(-1.0f, 0.0f, 2.0f));
	BoundsMath::Add(box, vec3(3.0f, 5.0f, 1.0f));
	EXPECT_TRUE(BoundsMath::Valid(box));
	EXPECT_EQ(BoundsMath::Center(box), vec3(1.0f, 2.5f, 1.5f));

	const mat4 turn = glm::translate(mat4(1.0f), vec3(10.0f, 0.0f, 0.0f))
		* glm::rotate(mat4(1.0f), 0.7f, glm::normalize(vec3(1, 2, 3)));
	Bounds corners;

	for (int i = 0; i < 8; i++)
	{
		const vec3 corner(i & 1 ? box.Max.x : box.Min.x, i & 2 ? box.Max.y : box.Min.y, i & 4 ? box.Max.z : box.Min.z);
		BoundsMath::Add(corners, vec3(turn * vec4(corner, 1.0f)));
	}
	const Bounds moved = BoundsMath::Transform(box, turn);
	for (int i = 0; i < 3; i++)
	{
		EXPECT_NEAR(moved.Min[i], corners.Min[i], 1e-4f);
		EXPECT_NEAR(moved.Max[i], corners.Max[i], 1e-4f);
	}
}

TEST(Shapes, AddsOnlyWhatALibraryLacks)
{
	Library library;
	const Ref<Mesh> own = Shapes::Cube("engine/Cube", 3.0f);
	library.Add(own);

	Shapes::AddTo(library);
	EXPECT_EQ(library.FindMesh("engine/Cube"), own);
	for (const std::string name : { "Sphere", "Cylinder", "Ramp", "Plane", "Default", "Grid" })
		EXPECT_TRUE(library.Contains(Shapes::Prefix + name)) << name;
}
