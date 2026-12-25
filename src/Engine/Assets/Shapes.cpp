#include "Shapes.hpp"

#include <glm/gtc/constants.hpp>

namespace IzEngine::Assets
{
	static Ref<Mesh> Finish(Ref<Mesh> mesh, const std::string& id, const std::string& name, const std::string& material)
	{
		mesh->Id = id;
		mesh->Name = name;

		SubMesh part;
		part.IndexCount = static_cast<uint32_t>(mesh->Indices.size());
		part.VertexCount = static_cast<uint32_t>(mesh->Vertices.size());
		part.Material = material;
		mesh->Parts.push_back(std::move(part));
		mesh->ComputeBounds();
		return mesh;
	}

	Ref<Mesh> Shapes::Cube(const std::string& id, float size, const std::string& material)
	{
		Ref<Mesh> mesh = Mesh::Create();
		for (int axis = 0; axis < 3; axis++)
		{
			for (const float sign : { -1.0f, 1.0f })
			{
				vec3 normal(0.0f);
				normal[axis] = sign;
				vec3 u(0.0f);
				u[(axis + 1) % 3] = 1.0f;
				const vec3 v = glm::cross(normal, u);
				const auto first = static_cast<uint32_t>(mesh->Vertices.size());

				for (int i = 0; i < 4; i++)
				{
					const float a = i == 1 || i == 2 ? 0.5f : -0.5f;
					const float b = i >= 2 ? 0.5f : -0.5f;
					Vertex vertex;

					vertex.Position = (normal * 0.5f + u * a + v * b) * size;
					vertex.Normal = normal;
					vertex.UV = vec2(a + 0.5f, 0.5f - b);
					mesh->Vertices.push_back(vertex);
				}
				for (const uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u })
					mesh->Indices.push_back(first + i);
			}
		}
		return Finish(std::move(mesh), id, "Cube", material);
	}

	Ref<Mesh> Shapes::Sphere(const std::string& id, float radius, int rings, const std::string& material)
	{
		Ref<Mesh> mesh = Mesh::Create();
		const int around = rings * 2;

		for (int y = 0; y <= rings; y++)
		{
			for (int x = 0; x <= around; x++)
			{
				const float down = static_cast<float>(y) / static_cast<float>(rings);
				const float turn = static_cast<float>(x) / static_cast<float>(around);
				const float theta = down * glm::pi<float>();
				const float phi = turn * glm::two_pi<float>();
				Vertex vertex;

				vertex.Normal =
					vec3(std::sin(theta) * std::cos(phi), std::cos(theta), -std::sin(theta) * std::sin(phi));
				vertex.Position = vertex.Normal * radius;
				vertex.UV = vec2(turn, down);
				mesh->Vertices.push_back(vertex);
			}
		}
		for (int y = 0; y < rings; y++)
		{
			for (int x = 0; x < around; x++)
			{
				const auto a = static_cast<uint32_t>(y * (around + 1) + x);
				const uint32_t b = a + static_cast<uint32_t>(around) + 1;

				if (y > 0)
					mesh->Indices.insert(mesh->Indices.end(), { a, b, a + 1 });
				if (y < rings - 1)
					mesh->Indices.insert(mesh->Indices.end(), { a + 1, b, b + 1 });
			}
		}
		return Finish(std::move(mesh), id, "Sphere", material);
	}

	Ref<Mesh> Shapes::Plane(const std::string& id, float size, const std::string& material)
	{
		Ref<Mesh> mesh = Mesh::Create();
		for (int i = 0; i < 4; i++)
		{
			const float a = i == 1 || i == 2 ? 0.5f : -0.5f;
			const float b = i >= 2 ? -0.5f : 0.5f;
			Vertex vertex;

			vertex.Position = vec3(a, 0.0f, b) * size;
			vertex.UV = vec2(a + 0.5f, b + 0.5f);
			mesh->Vertices.push_back(vertex);
		}
		mesh->Indices = { 0, 1, 2, 0, 2, 3 };
		return Finish(std::move(mesh), id, "Plane", material);
	}
}
